#!/usr/bin/env python3
"""A deliberately small MQTT 3.1.1 broker used by the OpenMQTT integration tests.

It is not a general purpose broker: no persistence, no auth, no TLS.
It implements just enough of the protocol for automated tests:

    CONNECT / CONNACK
    SUBSCRIBE / SUBACK        (topic filters with + and #)
    UNSUBSCRIBE / UNSUBACK
    PUBLISH QoS 0, 1 and 2    (routes to matching subscribers)
    PINGREQ / PINGRESP
    DISCONNECT

Extra behaviour used by tests:
    --drop-once   after the first SUBACK, close that connection a moment later so the
                  client exercises its automatic reconnect + re-subscribe path.

Usage:
    python Tests/mini_broker.py --port 18830 --verbose
    python Tests/mini_broker.py --port 18831 --drop-once
"""

import argparse
import socket
import ssl
import struct
import sys
import threading

DEFAULT_MAX_PACKET = 32 * 1024 * 1024


def read_exact(conn, count):
    chunks = []
    remaining = count
    while remaining > 0:
        chunk = conn.recv(remaining)
        if not chunk:
            raise ConnectionError("connection closed")
        chunks.append(chunk)
        remaining -= len(chunk)
    return b"".join(chunks)


def encode_length(length):
    out = bytearray()
    while True:
        digit = length % 128
        length //= 128
        if length > 0:
            digit |= 0x80
        out.append(digit)
        if length == 0:
            return bytes(out)


def topic_matches(topic_filter, topic):
    filter_parts = topic_filter.split("/")
    topic_parts = topic.split("/")

    for index, part in enumerate(filter_parts):
        if part == "#":
            return True
        if index >= len(topic_parts):
            return False
        if part != "+" and part != topic_parts[index]:
            return False

    return len(filter_parts) == len(topic_parts)


class MiniBroker:
    def __init__(self, host, port, verbose, drop_once, max_packet, tls_cert=None, tls_key=None, tls_ca=None):
        self.host = host
        self.port = port
        self.verbose = verbose
        self.drop_once = drop_once
        self.max_packet = max_packet
        self.clients = {}  # connection -> list of topic filters
        self.lock = threading.Lock()
        self.dropped_once = False
        self.server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.server.bind((host, port))
        self.server.listen(16)

        self.tls_context = None
        if tls_cert and tls_key:
            self.tls_context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            self.tls_context.load_cert_chain(tls_cert, tls_key)
            self.tls_context.minimum_version = ssl.TLSVersion.TLSv1_2
            if tls_ca:
                # Presence of a CA means mutual TLS: reject clients without a valid cert.
                self.tls_context.load_verify_locations(tls_ca)
                self.tls_context.verify_mode = ssl.CERT_REQUIRED

    def log(self, message):
        if self.verbose:
            print(f"[broker:{self.port}] {message}", flush=True)

    def serve_forever(self):
        scheme = "tls" if self.tls_context else "tcp"
        self.log(f"listening on {scheme}://{self.host}:{self.port}")
        while True:
            conn, address = self.server.accept()
            self.log(f"connection from {address[0]}:{address[1]}")
            threading.Thread(target=self.handle_client, args=(conn,), daemon=True).start()

    def read_packet(self, conn):
        first = read_exact(conn, 1)[0]
        multiplier = 1
        length = 0
        while True:
            digit = read_exact(conn, 1)[0]
            length += (digit & 0x7F) * multiplier
            if not digit & 0x80:
                break
            multiplier *= 128
            if multiplier > 128 ** 4:
                raise ValueError("malformed remaining length")
        if length > self.max_packet:
            raise ValueError("packet too large")
        body = read_exact(conn, length) if length else b""
        return first, body

    def schedule_drop(self, conn):
        def drop():
            try:
                conn.shutdown(socket.SHUT_RDWR)
                self.log("dropped connection (--drop-once)")
            except OSError:
                pass

        threading.Timer(0.3, drop).start()

    def handle_client(self, conn):
        if self.tls_context:
            try:
                conn = self.tls_context.wrap_socket(conn, server_side=True)
                self.log("TLS handshake ok")
            except (ssl.SSLError, OSError) as exc:
                self.log(f"TLS handshake failed: {exc}")
                try:
                    conn.close()
                except OSError:
                    pass
                return

        try:
            while True:
                header, body = self.read_packet(conn)
                packet_type = header >> 4

                if packet_type == 1:  # CONNECT
                    self.log("CONNECT")
                    conn.sendall(bytes([0x20, 0x02, 0x00, 0x00]))

                elif packet_type == 8:  # SUBSCRIBE
                    packet_id = struct.unpack("!H", body[:2])[0]
                    filters, index = [], 2
                    while index < len(body):
                        name_length = struct.unpack("!H", body[index:index + 2])[0]
                        index += 2
                        name = body[index:index + name_length].decode("utf-8")
                        index += name_length
                        index += 1  # requested QoS
                        filters.append(name)

                    with self.lock:
                        self.clients.setdefault(conn, []).extend(filters)

                    self.log(f"SUBSCRIBE {filters}")
                    payload = struct.pack("!H", packet_id) + bytes([1] * len(filters))
                    conn.sendall(bytes([0x90]) + encode_length(len(payload)) + payload)

                    if self.drop_once and not self.dropped_once:
                        self.dropped_once = True
                        self.schedule_drop(conn)

                elif packet_type == 10:  # UNSUBSCRIBE
                    packet_id = struct.unpack("!H", body[:2])[0]
                    self.log("UNSUBSCRIBE")
                    conn.sendall(bytes([0xB0, 0x02]) + struct.pack("!H", packet_id))

                elif packet_type == 3:  # PUBLISH
                    qos = (header >> 1) & 0x03
                    name_length = struct.unpack("!H", body[:2])[0]
                    topic = body[2:2 + name_length].decode("utf-8")
                    index = 2 + name_length
                    packet_id = None
                    if qos > 0:
                        packet_id = struct.unpack("!H", body[index:index + 2])[0]
                        index += 2
                    payload = body[index:]

                    self.log(f"PUBLISH {topic} qos={qos} bytes={len(payload)}")

                    if qos == 1:
                        conn.sendall(bytes([0x40, 0x02]) + struct.pack("!H", packet_id))
                    elif qos == 2:
                        conn.sendall(bytes([0x50, 0x02]) + struct.pack("!H", packet_id))

                    self.route(topic, payload)

                elif packet_type == 6:  # PUBREL (QoS 2 handshake)
                    packet_id = struct.unpack("!H", body[:2])[0]
                    self.log("PUBREL")
                    conn.sendall(bytes([0x70, 0x02]) + struct.pack("!H", packet_id))

                elif packet_type == 12:  # PINGREQ
                    conn.sendall(bytes([0xD0, 0x00]))

                elif packet_type == 14:  # DISCONNECT
                    self.log("DISCONNECT")
                    break

        except (ConnectionError, OSError, ValueError):
            pass
        finally:
            with self.lock:
                self.clients.pop(conn, None)
            try:
                conn.close()
            except OSError:
                pass

    def route(self, topic, payload):
        encoded_topic = topic.encode("utf-8")
        packet = bytes([0x30]) + encode_length(2 + len(encoded_topic) + len(payload)) \
            + struct.pack("!H", len(encoded_topic)) + encoded_topic + payload

        with self.lock:
            targets = [
                conn for conn, filters in self.clients.items()
                if any(topic_matches(topic_filter, topic) for topic_filter in filters)
            ]

        for conn in targets:
            try:
                conn.sendall(packet)
                self.log(f"  -> delivered {len(payload)} bytes")
            except OSError:
                pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=18830)
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--drop-once", action="store_true")
    parser.add_argument("--max-packet", type=int, default=DEFAULT_MAX_PACKET)
    parser.add_argument("--tls-cert", default=None)
    parser.add_argument("--tls-key", default=None)
    parser.add_argument("--tls-ca", default=None)
    args = parser.parse_args()

    broker = MiniBroker(args.host, args.port, args.verbose, args.drop_once, args.max_packet,
                        args.tls_cert, args.tls_key, args.tls_ca)
    try:
        broker.serve_forever()
    except KeyboardInterrupt:
        print(f"[broker:{args.port}] stopping", flush=True)
        sys.exit(0)


if __name__ == "__main__":
    main()
