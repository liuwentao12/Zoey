# 本地语音交互

Zoey 通过 Linux 的默认音频输入和输出设备工作，不绑定麦克风型号。语音操作由用户明确开启，音频不会上传到任何服务。首版使用 `arecord` 录音、[whisper.cpp](https://github.com/ggml-org/whisper.cpp) 识别、[eSpeak NG](https://github.com/espeak-ng/espeak-ng) 本地普通话朗读（基础合成而非神经网络音色）。LLM 仍由现有本地模型服务提供。

## Debian 12 ARM64 准备

安装系统工具（普通文字聊天无需安装这两项）：

```bash
sudo apt update
sudo apt install alsa-utils espeak-ng
```

按照 whisper.cpp 的官方说明构建 ARM64 原生 `whisper-cli`，提前下载支持中文的模型（例如 multilingual base，而非 `base.en`）。首次准备文件需网络，运行时不需要网络。将工具路径及已有模型文件传给 Zoey：

```bash
export ZOEY_WHISPER_CLI="$HOME/whisper.cpp/build/bin/whisper-cli"
export ZOEY_WHISPER_MODEL="$HOME/whisper.cpp/models/ggml-base.bin"
bash demo.sh
```

也可以在助手聊天页打开「语音设置」，直接浏览本地 Whisper 程序和模型文件，设置识别语言、录音设备名称和朗读程序/语音。保存立即生效并在下次启动恢复，不需重启 Zoey；录音或朗读进行中不会更换配置。环境变量在启动时仍覆盖保存的对应设置。界面只检查程序是否可执行及模型文件是否可读，实际麦克风和扬声器需用真实录音/朗读验收。ALSA 输入设备默认 `default`，可使用 `arecord -L` 查看实际设备名称；也支持 `ZOEY_RECORD_DEVICE`。

若工具已在 PATH 上可省略 `ZOEY_WHISPER_CLI`。模型位置按实际下载路径设置，不会自动下载。可通过 `ZOEY_VOICE_LANGUAGE` 修改识别语言（默认 zh），通过 `ZOEY_SPEAK_VOICE` 修改朗读语言（默认 cmn）。可用 `arecord -L` 与 `espeak-ng --voices` 本机检查音频设备和安装情况。本地语音程序路径支持环境变量 `ZOEY_RECORD_COMMAND` 和 `ZOEY_SPEAK_COMMAND`，不是 shell 命令。

## 使用与验收

1. 启动 Zoey 与本地模型，进入助手聊天页。输入框为空时点击「开始录音」，说一句话后点击「停止录音」（最长 15 秒）。
2. 等待本地语音识别，文字会出现在输入框。核对/编辑后点击发送；录音结果不会自行发送，也不会绕过设备控制路径。
在「设备中心 → 自动化」也可点击「语音描述规则」，使用相同的本地录音和 Whisper 设置。识别文字仅填入当前规则输入框（也可用于补充澄清），不会自动调用模型或控制设备；核对 ID、时间和动作后正常点击 AI 生成规则，再可视化检查、保存停用并明确启用。切换设备页或离开当前页面会取消该次录音/识别，文字不会串入普通聊天或其他页。

3. 模型回复后点击「朗读回复」，听到本地合成音；可以通过「取消语音」立即停止录音、识别或朗读。切换到其他页面、清空会话也会取消当前语音操作。
4. 使用无麦克风、无模型、离线且模型未配置等情况测试友好错误，确认文字聊天仍可用。关闭 Internet 但保留本地服务，重复上述流程，确认本地性。录音临时 WAV 和识别文本在操作结束或取消后清除（异常进程终止可能留下临时文件），不会加入聊天历史；仅明确发送的文本沿用原来的历史配置。
5. 实机记录从停止录音到文字出现的延迟及识别准确率，检查普通话朗读可懂度。CI 使用模拟进程检查异步状态、WAV、限额、取消及 Qt 输入/朗读流程，不代表真实硬件或语音模型性能。

后续可替换为支持完全离线的神经网络 TTS，并基于 RK3588 实测优化 ASR 模型大小、线程及延迟。
