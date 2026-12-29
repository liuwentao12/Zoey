#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
cmake --preset debug
cmake --build --preset debug --target Zoey --parallel 2
export ZOEY_SHOWCASE=1 ZOEY_DEVICE_IDS=alpha,beta ZOEY_VIRTUAL_IDS=alpha,beta
export ZOEY_VIRTUAL_CAPS=state,switch
unset ZOEY_FAULT_TEST
exec bash tools/virtual.sh ./build/debug/src/Zoey
