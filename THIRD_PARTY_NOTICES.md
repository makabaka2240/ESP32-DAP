# 第三方代码与许可证

本项目的原创代码、配置与文档采用 [Apache License 2.0](LICENSE)。第三方代码保留各自的版权与许可声明，不因根目录许可证而改变授权。

## 仓库内的 CMSIS-DAP / DAPLink 代码

| 文件 | 来源 | 许可证 |
| --- | --- | --- |
| `driver/cmsis_dap/DAP.c`、`DAP.h` | ARM CMSIS-DAP；文件头另含 Cypress Semiconductor 版权声明 | Apache-2.0 |
| `driver/cmsis_dap/SW_DP.c`、`SWO.c` | ARM CMSIS-DAP | Apache-2.0 |
| `driver/cmsis_dap/dap_strings.h` | ARM CMSIS-DAP / DAPLink 相关字符串接口 | Apache-2.0 |
| `board/info_board.h` | ARM DAPLink 板卡信息接口 | Apache-2.0 |

上游项目：[CMSIS-DAP](https://github.com/ARM-software/CMSIS-DAP)、[DAPLink](https://github.com/ARMmbed/DAPLink)。这些文件保留原始文件头中的版权、版本和许可声明；本项目适配文件另有修改说明。现有目录没有记录这些代码对应的精确上游提交，文件头版本信息不等同于完整提交来源记录。

## ESP-IDF 与自动下载的组件

| 依赖 | 当前锁定版本 | 主要许可证 | 来源 |
| --- | --- | --- | --- |
| ESP-IDF | 5.5.4 | Apache-2.0；内含第三方组件遵循各自许可 | https://github.com/espressif/esp-idf |
| espressif/tinyusb | 0.21.0~1 | MIT；内含第三方部分遵循各自许可 | https://github.com/espressif/tinyusb |
| espressif/mdns | 1.13.1 | Apache-2.0 | https://github.com/espressif/esp-protocols/tree/master/components/mdns |
| igrr/rfc2217-server | 0.4.0 | Apache-2.0 | https://github.com/igrr/rfc2217-server |

组件版本与校验信息见 `dependencies.lock`。`managed_components/` 由 ESP-IDF Component Manager 下载，不纳入源码版本管理。其中的 `LICENSE`、`LICENSE.txt` 及文件头声明均须保留。

TinyUSB 当前版本的 MIT 许可证副本位于 [licenses/TinyUSB-MIT.txt](licenses/TinyUSB-MIT.txt)。Apache-2.0 全文见根目录 [LICENSE](LICENSE)。

## 再分发

- 保留源码原有版权、许可及适用的 NOTICE；修改第三方文件时标明修改。
- 发布固件时，随发布包附带 `LICENSE`、本文件、`licenses/`，以及实际构建所使用的 ESP-IDF 与组件中适用的其他许可和 NOTICE。此清单不是 ESP-IDF 全部传递依赖的完整清单。
- 根目录许可证不授予 ARM、Espressif、Cypress 或其他第三方的商标使用权。

## USB 测试版固件

`scripts/release.py` 收集 ESP-IDF、FreeRTOS、Picolibc / Newlib、Mbed TLS、ESP PHY、托管组件和 GCC 运行库的许可文本及其同目录 NOTICE 文件。GCC 运行库例外见包内 `licenses/toolchain/gcc/COPYING.RUNTIME`。ESP-IDF 使用的 TLSF 内存分配器由 Matthew Conte 编写，许可见 [BSD-3-Clause](licenses/TLSF-BSD-3-Clause.txt)。收录组件的许可文件不表示该组件的全部代码已链接到 USB 镜像。变更组件、工具链或启用其他功能时需重新核对实际链接的依赖。
