# 参与开发

1. 使用 ESP-IDF v5.5.4 和 ESP32-S3 工具链。在新克隆的项目根目录执行 `idf.py build`。首次构建会下载锁定的组件。
2. 在有 Python 3 和 C 编译器的 Linux 或 macOS 环境执行 `python3 -m unittest discover -s tests -v`，检查 EDAP 协议和热点配置边界。
3. 若修改 USB、网络或共享逻辑，请同时验证默认 USB 构建以及通过 `idf.py menuconfig` 启用 Wi-Fi 后的构建。搭配硬件时按[测试表](docs/TESTING.md)记录结果。
4. 提交一个主题明确的 PR，说明复现方法、改动、测试环境和未测项。保持 SWD 会话互斥、USB 串口优先、断连清理和 UART 单一读者规则。第三方代码请保留版权、许可和修改说明。

请勿提交本机配置、构建产物、设备回读镜像、个人凭据或私有 Pack。涉及安全问题请阅读 [SECURITY.md](SECURITY.md)。默认板型、引脚或版本变化时请同步手册、接线图、测试记录和更新日志。
