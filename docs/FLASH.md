# ESP32-DAP USB 版烧录说明

这个包写入的是 **ESP32-S3 探针**。它启用 CMSIS-DAP HID 和目标串口 CDC，默认没有无线服务。需要 Wi-Fi 时请从源码设置自己的热点密码并构建。

## 写入前

1. 核实板子是 ESP32-S3，具有 16 MiB Flash、80 MHz Octal PSRAM 和原生 USB。没有 PSRAM、使用 Quad PSRAM 或小容量 Flash 的板子需要重新配置编译。请勿对已启用安全启动、Flash 加密或有重要数据的板子直接使用此包。
2. 在下载目录执行 `sha256sum -c ESP32-DAP-v0.1.0-usb.zip.sha256`。Windows 可用 `Get-FileHash .\ESP32-DAP-v0.1.0-usb.zip -Algorithm SHA256` 对照旁边的校验文件。解压后进入含 `SHA256SUMS` 的目录，Linux 可执行 `sha256sum -c SHA256SUMS`。
3. 断开目标板，备份探针上需要保留的数据。**合并镜像会覆盖引导程序、分区表、NVS（含配网信息）和应用。** 不要依赖它清除整片 Flash。
4. 使用 USB 数据线连接下载口，关闭占用串口的软件。必要时按住 BOOT，短按 RESET / EN，然后松开 BOOT。确认实际端口号。

## 首次烧录

在独立 Python 虚拟环境中安装 esptool 4 系列，无需安装 ESP-IDF。将示例端口改为实际下载端口，例如 `COM7` 或 `/dev/ttyUSB0`。Windows 可将 `python` 换成 `py`。

```bash
python -m pip install "esptool>=4.8,<5"
python -m esptool --chip esp32s3 --port /dev/ttyACM0 write_flash 0x0 firmware/esp32_dap_merged.bin
```

也可在支持 ESP32-S3 的图形烧录工具中只选 `esp32_dap_merged.bin`，地址填 `0x0`。若使用分文件模式，按下表一次写入三个文件。两种方式选一种。

| 地址 | 文件 |
| --- | --- |
| `0x0` | `firmware/bootloader.bin` |
| `0x8000` | `firmware/partition-table.bin` |
| `0x10000` | `firmware/esp32_dap.bin` |

## 首次上电检查

重启后连接原生 USB OTG 口（GPIO19 / GPIO20），检查是否同时出现 CMSIS-DAP HID 与 CDC 串口。若只出现 CH340 / CP210x，检查是否接到了 USB 转 UART 口。保持目标板断开，短接 GPIO17 和 GPIO18，打开 CDC，设置 115200、8N1、DTR 开、关闭本地回显，发送文本检查回环。接目标板前拆除跳线。

当前为测试版，尚需真机验证。目标板请独立供电、使用 3.3 V 逻辑并共地。
