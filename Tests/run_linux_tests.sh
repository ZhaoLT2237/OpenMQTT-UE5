#!/bin/bash
# Runs the OpenMQTT integration tests headlessly on Linux.
#
# Expects the plugin and the test project to be checked out next to this script,
# and an Unreal Engine source build. Usage:
#
#   ./Tests/run_linux_tests.sh /home/user/UnrealEngine /path/to/Project.uproject
#
set -e

ENGINE=${1:-$HOME/UnrealEngine}
PROJECT=${2:-$PWD/TestProject5_3_2/TestProject5_3_2.uproject}
PROJECT_DIR=$(dirname "$PROJECT")
TESTS_DIR=$(cd "$(dirname "$0")" && pwd)
CERTS="$TESTS_DIR/certs"
LOG="$PROJECT_DIR/automation.log"
MARKERS=13

if [ ! -x "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" ]; then
    echo "UnrealEditor-Cmd not found under $ENGINE" >&2
    exit 2
fi
if [ ! -f "$CERTS/ca.crt" ]; then
    echo "Test PKI missing at $CERTS (run Tests/gen_certs.ps1 on Windows)" >&2
    exit 2
fi

pkill -f mini_broker.py 2>/dev/null || true
pkill -f UnrealEditor-Cmd 2>/dev/null || true
sleep 1

python3 "$TESTS_DIR/mini_broker.py" --port 18830 > "$TESTS_DIR/broker-18830.log" 2>&1 &
python3 "$TESTS_DIR/mini_broker.py" --port 18831 --drop-once > "$TESTS_DIR/broker-18831.log" 2>&1 &
python3 "$TESTS_DIR/mini_broker.py" --port 18883 --tls-cert "$CERTS/server.crt" --tls-key "$CERTS/server.key" > "$TESTS_DIR/broker-18883.log" 2>&1 &
python3 "$TESTS_DIR/mini_broker.py" --port 18885 --tls-cert "$CERTS/wronghost.crt" --tls-key "$CERTS/wronghost.key" > "$TESTS_DIR/broker-18885.log" 2>&1 &
python3 "$TESTS_DIR/mini_broker.py" --port 18886 --tls-cert "$CERTS/server.crt" --tls-key "$CERTS/server.key" --tls-ca "$CERTS/ca.crt" > "$TESTS_DIR/broker-18886.log" 2>&1 &
python3 "$TESTS_DIR/mini_broker.py" --port 18887 --tls-cert "$CERTS/expired.crt" --tls-key "$CERTS/expired.key" > "$TESTS_DIR/broker-18887.log" 2>&1 &
python3 "$TESTS_DIR/mini_broker.py" --port 18888 --tls-cert "$CERTS/incomplete.crt" --tls-key "$CERTS/incomplete.key" > "$TESTS_DIR/broker-18888.log" 2>&1 &
sleep 2

cd "$PROJECT_DIR"
OPENMQTT_TLS_DIR="$CERTS" xvfb-run -a "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$PROJECT" \
    -ExecCmds="Automation RunTests OpenMQTT" \
    -TestExit="Automation Test Queue Empty" \
    -nullrhi -unattended -nosplash -NoSound -stdout -FullStdOutLogOutput > "$LOG" 2>&1 &
EDITOR_PID=$!

for _ in $(seq 1 120); do
    if ! kill -0 $EDITOR_PID 2>/dev/null; then break; fi
    if [ "$(grep -c OPENMQTT_INTEGRATION_TEST_PASS "$LOG" 2>/dev/null || echo 0)" -ge $MARKERS ]; then
        sleep 3
        break
    fi
    sleep 2
done

kill $EDITOR_PID 2>/dev/null || true
pkill -f mini_broker.py 2>/dev/null || true

echo "=== results ==="
grep -o 'OPENMQTT_INTEGRATION_TEST_[A-Z]*\[[A-Za-z0-9]*\]' "$LOG" | sort | uniq -c
echo "=== crashes ==="
grep -E 'Signal 11|Fatal error' "$LOG" | tail -3 || true
