# MQTT 传输

Transport 封装 libmosquitto 的异步网络线程，回调通过排队信号交给 Qt 事件循环。连接成功后重新订阅，销毁前停止线程。Broker 独立部署。见[协议和部署](../../docs/devices.md)。
