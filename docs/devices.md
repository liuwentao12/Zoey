# MQTT 设备管理

单节点模式下，网关和节点使用相同的 `ZOEY_DEVICE_ID`，默认值为 `node-01`。ID 由 1 到 32 个英文字母、数字、下划线或短横线组成。升级时将 ID 设置为原主题中 `zoey/v1/` 后的节点名即可沿用原主题。

## 多节点配置

设置 `ZOEY_DEVICE_IDS` 后，网关按列表顺序创建独立连接和设备页，忽略单节点设置。可指定 1 到 16 个不同的 ID，以英文逗号分隔，不加空格。空项、重复或非法 ID 会使整组配置失效。节点仍使用各自的 ID，不会自动发现新设备。

运行 `ZOEY_DEVICE_IDS=alpha,beta bash tools/virtual.sh` 可同时启动两个虚拟节点。发送「打开设备 beta」，确认只有 beta 开启。使用「设备状态 alpha」核对另一节点。多节点模式下，省略 ID 或指定未知 ID 均不会执行操作。设备页的操作始终绑定该页 ID。

## 本机演示

在 Debian 12 图形桌面的仓库根目录运行以下命令。

```bash
sudo apt update
sudo apt install build-essential cmake pkg-config qtbase5-dev fonts-noto-cjk libmosquitto-dev mosquitto python3-paho-mqtt
bash tools/virtual.sh
```

脚本在回环地址的临时端口启动 Broker 和 Python 虚拟节点，关闭窗口后清理进程。正常启动网关可运行 `bash demo.sh`。

1. 进入「设备中心」，核对节点 ID 和在线状态，切换开关并查看回执。
2. 在聊天框分别发送「设备状态」「打开设备」「关闭设备」。仅精确匹配的口令直接访问设备，不进入模型历史。
3. 本地模型就绪后，在设备中心输入「帮我关闭设备」并解析。先取消并检查状态，再确认并核对回执。聊天回复不能代替执行回执。

## 通信约定

通过 `ZOEY_MQTT_HOST`、`ZOEY_MQTT_PORT` 配置 Broker，默认为 `127.0.0.1:1883`。可设置 `ZOEY_MQTT_USER` 和 `ZOEY_MQTT_PASSWORD`。当前采用明文 MQTT，仅用于受信隔离网络。按节点限制主题权限，不对公网开放。

所有主题使用前缀 `zoey/v1/<id>/`。消息不保留，命令和回执使用 QoS 1。请求编号为 32 位小写十六进制字符串。

| 后缀 | 发送方 | 内容 |
| --- | --- | --- |
| `state` | 节点 | 周期发送 `ON` 或 `OFF`，离线时发送 `OFFLINE` |
| `set` | 网关 | `<请求编号>:ON` 或 `<请求编号>:OFF` |
| `ack` | 节点 | 原请求编号、冒号与实际状态，失败时状态为 `ERROR` |

虚拟节点每 2 秒上报。网关 12 秒未收到有效状态或有效开关回执即判离线。每个节点独立等待一个命令，4 秒未收到匹配回执则提示结果未知。

## 集成测试

```bash
ZOEY_INTEGRATION=1 cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --preset debug
```

测试覆盖 ID 校验、自定义主题、命令往返、错误编号超时和界面口令分流。虚拟节点测试不验证外部硬件或模型理解准确度。
