#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export ZOEY_MQTT_HOST=127.0.0.1
unset ZOEY_MQTT_USER ZOEY_MQTT_PASSWORD
export ZOEY_MQTT_PORT="$(/usr/bin/python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')"
export ZOEY_SIMULATED=1
dir=$(mktemp -d)
cleanup() {
    if [[ -n "${node:-}" ]]; then kill "$node" 2>/dev/null || :; fi
    if [[ -n "${broker:-}" ]]; then kill "$broker" 2>/dev/null || :; fi
    rm -f "$dir/mqtt.conf" "$dir/broker.log"
    rmdir "$dir"
}
trap cleanup EXIT
printf 'listener %s 127.0.0.1\nallow_anonymous true\n' "$ZOEY_MQTT_PORT" > "$dir/mqtt.conf"
"$(command -v mosquitto || echo /usr/sbin/mosquitto)" -c "$dir/mqtt.conf" >"$dir/broker.log" 2>&1 &
broker=$!
sleep 0.4
kill -0 "$broker" || { cat "$dir/broker.log"; exit 1; }
/usr/bin/python3 tools/device.py &
node=$!
sleep 0.4
kill -0 "$node"
if [[ $# == 0 ]]; then
    bash demo.sh
else
    "$@"
fi
