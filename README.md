# Zoey — Local AI and IoT Edge Hub

**Experimental, early-stage | C++17 · Qt · ARM Linux · llama.cpp**

Zoey is a desktop application for exploring **on-device AI** on ARM Linux boards such as the ROCK 5 ITX (RK3588). It connects a Qt interface to a locally managed llama.cpp inference server. The Device Center uses MQTT to monitor device status, send commands, and display acknowledgements.

## What works today

- Device tools via the OpenAI-compatible chat API. Read local status or confirm a proposed power change.
- MQTT discovery and a broker-specific SQLite directory. Discovered nodes do not gain control permissions.
- MQTT device management for up to 16 configured nodes, with user confirmation before sending model-suggested commands

- Live Linux host telemetry and on-demand local AI analysis of timestamped snapshots
- Qt desktop interface and asynchronous, multi-turn HTTP chat with a local model
- `ModelService` process management for starting, monitoring, and stopping `llama-server`
- CMake Debug/Release build presets, module architecture documentation, and a test scaffold
- Local Qwen3-4B inference via an OpenAI-compatible HTTP endpoint

**Planned** — streaming chat, voice input, and RK3588 NPU inference.

## System overview

```text
Chat             MainWindow → AppController → AiClient → llama-server
Model lifecycle  ModelService → llama-server
Service status   ModelService → AppController → MainWindow
Inference        llama-server → local GGUF model

Device control   Qt → Device Center → libmosquitto → MQTT broker → Device
```

## Build and explore

Requirements: pkg-config, libmosquitto-dev libqt5sql5-sqlite, CMake 3.21+, C++17 compiler, Qt 5/6 (Core, Widgets, Network, Sql). Qt Test is additionally required for Debug tests. A compatible llama.cpp server binary and local GGUF model are needed for inference.

```bash
cmake --preset debug
cmake --build --preset debug --parallel 2
./build/debug/src/Zoey
```

To run the controller and UI tests:

```bash
ctest --preset debug
```

Read [architecture](docs/architecture.md), [development guide](docs/development.md), and [configuration notes](config/README.md) before adapting model paths, ports, or dependencies. The current application does not automatically read the sample config files.

## Contributing and project status

This is a maintainer-led prototype, **not** a production-ready AI assistant or a security-hardened remote-control system. Reproducible bug reports, documentation corrections, platform test results, and small reviewable patches are welcome. Please open a GitHub issue to discuss larger changes before investing in implementation.

No open-source license has yet been selected for the repository. Public visibility alone does not grant reuse or redistribution rights; do not assume a license until the maintainer publishes one. Dependencies and model weights have their own licenses.

---

## 中文项目说明

Zoey 是一个运行在 ROCK 5 ITX 上的本地 AI + IoT 边缘智能中枢，基于 Qt/C++ 开发。

Zoey 将本地 AI 对话、网关监控和设备管理集成在同一个桌面应用中。

## 一键联动演示

![双虚拟节点联动的 Qt 运行截图](docs/ui/showcase.png)

截图来自 GitHub Actions 的 Qt 离屏测试，回执耗时仅代表此次本机模拟。

在 Debian 12 图形桌面按[演示指南](docs/devices.md)安装依赖，运行 `bash showcase.sh`。首次启动会编译应用。无需预先下载模型或连接外部硬件。

点击「开启 alpha」观察 beta 跟随，再点击「关闭 alpha」。动画表示状态变化后的联动方向，完成提示和耗时来自两个虚拟节点的实际 MQTT 回执。点击「查看自动化规则」可检查或更改本次演示规则。演示使用临时本机 Broker，关闭后清理。需要 AI 时可手动到「模型管理」加载。

## 模型管理

将单文件 GGUF 放入 `~/ZoeyModels`，点击「模型管理 → 重新扫描」。可按文件名保存上下文、线程、输出上限、温度、思考与工具开关。顶部下拉框切换模型，健康检查通过后记住选择。默认模型保留原来的 `-hf` 路径。详见[模型说明](config/README.md)。

模型管理页支持 HTTPS 单文件直链下载、取消和移至回收站。加载模型后可运行固定提示词测速，对照最近 30 次的首段延迟、生成速度和服务进程树 RSS。测量口径见[性能对比](config/README.md#性能对比)。

## 自动化

打开「设备中心 → 自动化」，选择每日时间或设备状态变化，再配置条件和目标开关。新规则默认停用，启用前会请求确认。规则仅在 Zoey 运行时生效，无需模型在线。详见[规则与双节点演示](docs/devices.md#自动化规则)。

## 设备管理

可配置 1 至 16 个具备开关能力的 MQTT 节点。设置 `ZOEY_DEVICE_IDS=node-01,node-02` 后，在「设备中心」按 ID 切换节点，查看设备状态、发送控制指令并核对设备回执。预设口令可直接走本地控制通道。由模型建议的操作需要用户确认后才会发送。

「设备目录」会自动列出广播能力的节点。未配置的节点仅供查看。旧节点需要定期向 `zoey/v1/<id>/capabilities` 发送 `state,switch` 才能继续接收控制指令。SQLite 保存设备 ID 和能力，不保存实时状态。

在设备页输入“现在开着吗？”或“请关闭当前设备”，点击「调用工具」。模型只能选择当前页提供的工具。查询直接显示网关读数，开关建议需在 30 秒内确认。普通聊天不调用这些工具。

按[设备管理演示指南](docs/devices.md)安装依赖后，在仓库根目录运行 `bash tools/virtual.sh`，即可使用虚拟节点验证控制流程。

## Architecture

当前已实现的流程：

```text
MainWindow → AppController → AiClient → llama-server
     ↑             ↑                       ↑
     └── 状态/结果 ──┘                  ModelService
                                      启动/健康检查/退出
```

`main.cpp` 组装模块；`ModelConfig` 为服务启动与对话请求提供同一份默认参数。以下是后续 AI + IoT 的目标架构：

```text
                    Zoey
               ROCK 5 ITX
                    │
                 Qt UI
                    │
                Zoey Core
             ┌──────┴──────┐
             │             │
        AI Manager    Device Manager
             │             │
       llama-server   MQTT Manager
             │             │
        Qwen3-4B       Mosquitto
                           │
                           ▼
                      IoT Devices
```

## Zoey 桌面助手

右上角切换深浅主题，下次启动时自动恢复。助手回复支持 Markdown 列表、强调和代码，复制按钮保留原文。侧边栏「历史会话」可开启本机保存、继续旧会话或删除单条记录。历史仅保存成功问答，草稿与失败请求不会写入。

![Zoey 深色对话界面](docs/ui/dark.png)

[上一版浅色首页](docs/ui/home.png)

[对话预览](docs/ui/chat.png) · [网关监控预览](docs/ui/gateway.png) · Qt 离屏测试截图，非 RK3588 实测。

进入「AI 助手」后按 Enter 发送问题，可选中消息文本或点击回复旁的复制按钮。左侧保留本机读数，切换到「网关监控」不会中断推理或清空输入。「新对话」会清空当前窗口和草稿，已保存的会话仍可从历史页打开。

每个趋势图保留最近 60 次读数，独立缩放，缺失值处断开。分析操作发送界面显示的最新快照，时间以快照为准，不包含整条曲线。截图测试使用测试控制器模拟模型就绪和回复，数值来自运行测试的主机。

- [窗口与交互逻辑](src/ui/mainwindow.cpp) 通过 Qt 信号连接 AppController，使用 QStackedWidget 切换视图。
- [视觉组件](src/ui/visuals.h) 用 QPainter 绘制标识、图标和曲线，无需额外图标字体。
- [界面主题](src/ui/theme.h) 集中管理 QSS 样式。

## 网关实机演示

在开发板图形桌面的仓库根目录运行 `bash demo.sh`，脚本依次构建 Debug、运行测试、启动窗口。
Debian 12 构建依赖为 build-essential、cmake、qtbase5-dev、pkg-config、libmosquitto-dev libqt5sql5-sqlite。模型路径和缓存要求见[配置说明](config/README.md)。
默认模型使用 `-hf`，首次运行需准备好权重和网络。若端口 8080 已占用，请先确认原服务的用途。

1. 核对面板时间每两秒更新。最高温区来自可读取的 /sys/class/thermal/thermal_zone*，可能是 GPU 或 SoC。内存为 1 − MemAvailable/MemTotal，根分区按已用与普通用户可用空间计算，1 分钟平均负载不是百分比。缺失指标显示不可用。
2. 等待“模型已就绪”，点击“分析网关状态”。对话区记录面板最新快照，面板继续刷新。可用 `free -m`、`df -h /`、`cat /proc/loadavg` 交叉核对。
3. 追问“刚才的内存使用率是多少？”，再点击“新对话”清空。若需比较两次，请再次点击分析后再追问。模型只收到点击时的读数和保留的会话历史，无法实时读取硬件或执行控制。

## Features

- Qt/C++ 桌面应用
- ROCK 5 ITX 本地运行
- Qwen3-4B 本地大模型
- llama.cpp 推理服务
- 本地 HTTP API
- 自动启动模型服务、加载健康检查和进程退出状态通知
- 多轮非流式对话、上下文裁剪、新对话、忙碌提示和请求错误展示
- 设备工具调用（查询状态、确认开关建议）
- 后续规划：语音、RAG 和 RK3588 NPU 加速

## Current Progress

- [x] Zoey Qt 基础界面
- [x] 统一构建入口、模块目录与基础回归测试
- [x] ROCK 5 ITX 本地部署 llama.cpp
- [x] Qwen3-4B Q4_K_M 本地推理
- [x] OpenAI Compatible HTTP API
- [x] Qt 自动启动 / 管理 AI 服务
- [x] Qt AI 对话界面
- [ ] Mosquitto Broker
- [x] 多设备管理（MQTT 状态上报、指令下发与回执）
- [x] 设备自动发现、能力描述与 SQLite 目录
- [x] AI Tool Calling（设备查询与开关）
- [ ] RK3588 NPU 推理

## Tech Stack

`C++` · `Qt` · `Linux` · `MQTT` · `Mosquitto` · `llama.cpp` · `Qwen3` · `RK3588`

## Goal

Zoey 最终将成为一个可扩展的个人边缘 AI 系统：

```text
感知设备状态
     ↓
理解环境信息
     ↓
AI 推理与决策
     ↓
调用工具
     ↓
控制 IoT 设备
```

> Local AI. Local Devices. Local Intelligence.

## 项目目录

```text
Zoey/
├── CMakeLists.txt          # 项目统一构建入口
├── CMakePresets.json       # Debug / Release 构建配置
├── src/
│   ├── main.cpp            # 程序入口与模块组装
│   ├── common/             # Core 与 AI 共享的对话数据类型
│   ├── ui/                 # 窗口与用户交互
│   ├── core/               # 应用状态与业务协调
│   ├── ai/                 # 模型参数、进程管理与 HTTP 对话客户端
│   ├── devices/            # 设备状态管理
│   └── mqtt/               # MQTT 传输
├── config/                 # 共享配置示例
├── tests/                  # 核心与界面测试
├── docs/                   # 架构和开发指南
└── build/                  # 编译产物（不提交）
```

当前仓库已实现 Qt 对话界面、`AppController` 协调、llama-server 自动启动和异步多轮 HTTP 对话。Core 保存成功的 user/assistant 问答，每次请求携带保留的历史和本次输入；失败请求不加入历史。“新对话”清空模型上下文和界面记录，生成期间不可清空。

`startListening()` 保留为原型演示入口，尚未实现录音。

历史默认最多保留 8 个完整轮次，消息内容默认采用 4096 个 UTF-8 字节预算；空间不足时按最旧轮次裁剪，单条输入过长则提示缩短并保留输入框内容。字节预算不是精确的 token 计数，实际容量仍由模型服务判定；详见 [配置说明](config/README.md)。默认关闭历史保存。开启后，后续成功问答以明文存储在本机 QSettings 中，每个会话最多 50 轮，保留最新 30 个会话。关闭保存不会删除已有记录，可以在历史页单独删除。历史展示与发送给模型的上下文分别管理。

默认模型、服务地址、路径及超时统一位于 [ModelConfig](src/ai/modelconfig.h)。服务就绪前拒绝推理请求；尚未实现对话取消、服务自动重启和流式输出。

## 构建与运行

依赖 pkg-config、libmosquitto-dev libqt5sql5-sqlite、CMake 3.21+、C++17 编译器和 Qt 5/6 Core、Widgets、Network、Sql；Debug 测试额外需要 Qt Test。以下命令供手动构建时在项目根目录执行：

```bash
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --preset debug
./build/debug/src/Zoey
```

Qt Creator 打开根目录的 `CMakeLists.txt`。Release 构建：

```bash
cmake --preset release
cmake --build --preset release --parallel 2
./build/release/src/Zoey
```

首次阅读源码时，可以从 [源码阅读与 Review](docs/development.md#源码阅读与-review) 跟踪一次对话，再对照 [架构与模块边界](docs/architecture.md)。配置约定见 [config/README.md](config/README.md)；示例目前尚未由应用读取。
