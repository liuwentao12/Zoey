# Zoey 台灯演示

## 无硬件验收

在 Debian 12 图形桌面、仓库根目录运行。先安装依赖。

```bash
sudo apt update
sudo apt install build-essential cmake pkg-config qtbase5-dev fonts-noto-cjk libmosquitto-dev mosquitto python3-paho-mqtt
bash tools/virtual.sh
```

脚本启动仅监听 127.0.0.1 的临时 Mosquitto 和 Python 节点，使用独立端口。关闭窗口后脚本清理自己启动的进程。不要同时运行第二个 Zoey 实例。首次构建需等待，模型服务仍使用原项目配置。

1. 进入「设备中心」，等候心跳，确认标题标注「虚拟台灯」。点开灯，查看节点回执和终端 Virtual LED ON。
2. 切到「AI 助手」，单独发送「台灯状态」「关闭台灯」「打开台灯」。这三条精确口令直接走设备通道，无需模型，不进入模型历史。其他聊天回复不代表执行结果。
3. 本地模型就绪后，在设备中心输入「帮我把灯熄掉」，点解析。模型只能建议 ON 或 OFF。先取消观察灯不变，再确认并查看回执。模型返回其他文本时不会执行。此入口独立于聊天上下文。
4. 普通启动用 `bash demo.sh`，不要把模拟测试当作实物验证。设备离线、超时、模型未加载分别检查节点、Broker、llama-server 日志。

## 单台真实节点

演示限定一个逻辑台灯。真实节点和模拟节点不能共享同一 Broker。仅接低压 LED，不连接市电。先核对开发板原理图，默认 GPIO4 仅为外接普通 LED 示例，需串联合适限流电阻。可寻址 RGB 灯需要另外的驱动。

使用受信隔离局域网内的 Mosquitto，配置独立账号与主题权限。虚拟脚本的监听地址不能接入板卡。不要对公网开放端口。此版本使用明文 MQTT，不能在不受信任网络使用。建议仅允许网关向 set 写入、读取 state 和 ack，节点反向授权。Broker 需允许对应主题的订阅。不要保留 set 消息。若主机无固定 IP，请在路由器为网关保留地址。

网关端在仓库根目录运行，替换地址、用户名。密码通过终端读取。

```bash
export ZOEY_MQTT_HOST=192.168.1.20 ZOEY_MQTT_PORT=1883 ZOEY_MQTT_USER=zoey
read -rsp 'MQTT password: ' ZOEY_MQTT_PASSWORD
export ZOEY_MQTT_PASSWORD
bash demo.sh
unset ZOEY_MQTT_PASSWORD
```

节点端使用 ESP-IDF v5.4.2 的独立环境，CI 按此版本构建。先设置目标，再填写凭据。该工程使用 IDF 内置 mqtt 组件，尚未验证 ESP-IDF 6.x。不要上传含凭据的 sdkconfig、固件或构建目录。

```bash
cd firmware/lamp
idf.py set-target esp32c3
idf.py menuconfig
idf.py build
idf.py -p COM3 flash monitor
```

在 Zoey lamp 菜单填写 Wi-Fi、Broker 地址（例如 mqtt://192.168.1.20:1883）、节点账号、GPIO 和有效电平。将 COM3 换成实际串口。示例只读回 GPIO 电平，不能检测 LED 是否损坏。

## 线协议 v1

所有消息均不 retain。网关只接受活动心跳，不用保留消息判断上线。节点每 3 秒报告状态，12 秒无状态时标记离线。仅允许一个未完成请求，4 秒未获匹配回执时结果未知，不自动补发。QoS 1 可能重复，操作始终设置绝对电平。

| Topic | 内容 | QoS |
| --- | --- | --- |
| zoey/v1/lamp/state | ON、OFF 或遗嘱 OFFLINE | 0，遗嘱 1 |
| zoey/v1/lamp/set | 32 位小写十六进制请求号，冒号，ON 或 OFF | 1 |
| zoey/v1/lamp/ack | 同一请求号，冒号，ON、OFF 或 ERROR | 1 |

## 复现测试

```bash
ZOEY_INTEGRATION=1 cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --preset debug
```

集成测试会临时启动真实 Broker 和虚拟节点，覆盖发现、开灯、错误编号超时、关灯、聊天口令和否定句分流。无法验证真实无线网络、GPIO 接线或模型理解准确度。
