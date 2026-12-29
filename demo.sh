#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --preset debug
if [[ ! -x "$HOME/llama.cpp/build/bin/llama-server" ]]; then
    echo "未找到默认模型服务，仍可查看监控面板。请检查 ~/llama.cpp/build/bin/llama-server" >&2
fi
exec ./build/debug/src/Zoey
