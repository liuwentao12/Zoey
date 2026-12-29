#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export ZOEY_MQTT_HOST=127.0.0.1
unset ZOEY_MQTT_USER ZOEY_MQTT_PASSWORD
export ZOEY_MQTT_PORT="$(/usr/bin/python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')"
export ZOEY_SIMULATED=1
dir=$(mktemp -d)
nodes=()
cleanup() {
    for node in "${nodes[@]}"; do kill "$node" 2>/dev/null || :; done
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
if [[ ! -v ZOEY_DEVICE_IDS && ! -v ZOEY_DEVICE_ID && ! -v ZOEY_VIRTUAL_IDS ]]; then
    export ZOEY_DEVICE_ID=test-node
fi
ids=${ZOEY_VIRTUAL_IDS-${ZOEY_DEVICE_IDS-${ZOEY_DEVICE_ID-}}}
[[ "$ids" =~ ^[a-zA-Z0-9_-]{1,32}(,[a-zA-Z0-9_-]{1,32}){0,15}$ ]] || { echo "Invalid device IDs" >&2; exit 1; }
IFS=, read -ra configured <<< "$ids"
declare -A seen
for id in "${configured[@]}"; do
    [[ -z "${seen[$id]:-}" ]] || { echo "Duplicate device ID" >&2; exit 1; }
    seen[$id]=1
    ZOEY_DEVICE_ID="$id" /usr/bin/python3 tools/device.py &
    nodes+=("$!")
done
sleep 0.4
for node in "${nodes[@]}"; do kill -0 "$node"; done
if [[ $# == 0 ]]; then
    bash demo.sh
else
    "$@"
fi
