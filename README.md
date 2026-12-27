# ESP32-DAP

[English](README_EN.md) · [PC-DAP 上位机](https://github.com/makabaka2240/PC-DAP) · [完整手册](docs/GUIDE.md) · [接线](docs/hardware/pinout.md) · [烧录说明](docs/FLASH.md) · [验证记录](docs/TESTING.md)

用一块 **ESP32-S3** 给外部 MCU 烧录、调试和查看串口日志。电脑通过原生 USB 连接后，可同时使用 CMSIS-DAP HID 和 CDC 串口。自行启用 Wi-Fi 后，还可通过 EDAP 进行无线下载，或通过 RFC2217 使用同一路串口。

**v0.1.0 测试版** · ESP-IDF v5.5.4 · [Apache-2.0](LICENSE) · [更新日志](CHANGELOG.md)

> **默认仅 USB。** 旧版用户升级后如需无线，请重新设置热点密码并编译。HTTP、EDAP 和 RFC2217 均无应用层认证或 TLS，只能在可信隔离网络中使用。详见 [安全说明](SECURITY.md)。

## 接线

![ESP32-S3 与目标 MCU 的 SWD、复位、共地和 UART 接线](docs/images/wiring.svg)

使用 **3.3 V 逻辑**。目标板单独供电，务必共地。SWD 最少连接 GPIO15（SWCLK）、GPIO16（SWDIO）和 GND，建议加 GPIO6（NRST）。使用串口时再交叉连接 TX / RX。不要接入 5 V 信号。

## 第一次使用

1. 核对板型。默认配置需要 ESP32-S3、16 MiB Flash、Octal PSRAM 和原生 USB OTG。小容量 Flash 或其他 PSRAM 配置请先看[换板说明](docs/GUIDE.md#51-检查配置是否匹配硬件)。
2. **烧录探针**。如 Releases 中已有 USB 测试包，下载 ZIP 和同名 `.sha256`，按[烧录说明](docs/FLASH.md)操作。合并镜像从 `0x0` 写入，会覆盖 NVS。也可在 ESP-IDF v5.5.4 终端从源码构建，端口按实际修改。

   ```bash
   idf.py build
   idf.py -p /dev/ttyACM0 flash
   ```

3. 连接原生 USB 口，确认同时出现 `CMSIS-DAP HID` 和 `Target UART Bridge`。先断开目标板，短接 GPIO17 / 18 做[串口回环](docs/GUIDE.md#72-回环测试)，完成后拆掉跳线。
4. **连接目标 MCU**。按图接线后，用支持 CMSIS-DAP HID 的 OpenOCD、pyOCD 或 IDE 选择 SWD，先从 1 MHz 试起。查看 [STM32F1 示例](docs/GUIDE.md#62-openocd-示例连接-stm32f1)。具体芯片支持取决于电脑端工具和 Flash 算法，示例型号尚待实测。

## 配套上位机

使用 [PC-DAP](https://github.com/makabaka2240/PC-DAP) 可通过图形界面和命令行烧录目标 MCU、校验程序及查看串口波形。安装 [v0.1.0 USB 固件](https://github.com/makabaka2240/ESP32-DAP/releases/tag/v0.1.0) 后，请在上位机中选择 **有线 USB**。选择 Wi-Fi 前需自行启用无线并重烧探针。详见[配套说明](docs/PC_DAP.md)。

## 启用无线

运行 `idf.py menuconfig` → **ESP32-DAP**，勾选 Wi-Fi，设置独立 WPA2 密码（8～63 字节），保存后重新编译烧录。连接默认热点 `ESP32-DAP-Setup`，访问 `http://192.168.4.1/`。接入路由器后热点仍会保留。**含密码的固件请勿上传。**

| 接口 | 电脑端用法 |
| --- | --- |
| USB HID | SWD 下载和调试，64 字节 DAP 包，不支持 USB Bulk |
| USB CDC | UART1，默认 115200 / 8N1，USB 打开时优先 |
| HTTP 80 | [设备配网和状态查询](docs/GUIDE.md#8-wi-fi-配网与网络访问) |
| EDAP v1 · TCP 3240 | 自定义协议，需[配套上位机](docs/PC_DAP.md)，无法直接作为 GDB 服务使用 |
| RFC2217 · TCP 2217 | [无线串口](docs/GUIDE.md#9-使用-rfc2217-无线串口)，与 CDC 共用 UART1 |

USB 与 EDAP 互斥使用 SWD。当前未提供 JTAG、SWO、OTA、目标供电控制或电压自适应功能。

## 开发与反馈

- [工程结构和二次开发](docs/GUIDE.md#13-工程结构与二次开发) · [常见问题](docs/GUIDE.md#14-常见问题与排查)
- [贡献与测试](CONTRIBUTING.md) · [构建工作流](.github/workflows/build.yml) · [发布指南](docs/PUBLISH.md)
- 原创部分采用 [Apache-2.0](LICENSE)。CMSIS-DAP、TinyUSB、ESP-IDF 等依赖见[第三方许可](THIRD_PARTY_NOTICES.md)。硬件产品分发前请确认 USB VID/PID 使用权。
