#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# Fail early with an actionable dependency error instead of CMake's generic diagnostic.
if ! command -v pkg-config >/dev/null 2>&1 || ! pkg-config --exists libmosquitto; then
    echo "无法通过 pkg-config 找到 libmosquitto（MQTT 开发库）。" >&2
    echo "Debian 12: sudo apt update && sudo apt install pkg-config libmosquitto-dev" >&2
    echo "若已自行安装，请检查 PKG_CONFIG_PATH，再重试 bash demo.sh。" >&2
    exit 1
fi
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --preset debug
if [[ ! -x "$HOME/llama.cpp/build/bin/llama-server" ]]; then
    echo "未找到默认模型服务，仍可查看监控面板。请检查 ~/llama.cpp/build/bin/llama-server" >&2
fi
exec ./build/debug/src/Zoey
