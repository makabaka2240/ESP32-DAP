# 配套上位机 PC-DAP

[PC-DAP 上位机源码](https://github.com/makabaka2240/PC-DAP) · [安装与启动](https://github.com/makabaka2240/PC-DAP/blob/main/pc_dap_ui/README.md#安装与启动) · [版本列表](https://github.com/makabaka2240/PC-DAP/releases)

已对照 PC-DAP CLI 1.0.0 和 GUI 0.1.0 的源码核对接口定义。上位机和固件各自独立发版，真机联调尚待验证。

| 探针固件 | PC-DAP 连接方式 | 目标串口 |
| --- | --- | --- |
| [v0.1.0 预编译 USB 版](https://github.com/makabaka2240/ESP32-DAP/releases/tag/v0.1.0) | 选择有线 USB，刷新并选中 HID 探针 | CDC |
| v0.1.0 自行启用无线 | 有线 USB 或无线 Wi-Fi（EDAP v1，TCP 3240） | CDC 或 RFC2217（TCP 2217） |

上位机初始选择 Wi-Fi。使用预编译包时请先切换为有线 USB。需要无线时请按[手册第 8 节](GUIDE.md#8-wi-fi-配网与网络访问)设置热点密码并重烧。

**只用 USB 调试时**，可直接使用带 CMSIS-DAP HID 支持的 OpenOCD 或 IDE，参见[手册第 6 节](GUIDE.md#6-使用-usb-swd-下载与调试)。无线下载需要 EDAP 客户端。

已有 PC-DAP 源码和依赖时，在上位机目录中激活其 Python 环境，按需选择一种方式检查连接。

```bash
# USB 枚举。若只接了一台探针，可直接执行第二行
python remote_flash.py probes --transport usb
python remote_flash.py test --transport usb

# 无线。先启用无线固件、连到探针热点，或将地址换成设备的 STA IP
python remote_flash.py test --host 192.168.4.1
```

多个 USB 设备请按客户端说明提供完整序列号。连接测试只检查到探针的通信，不验证目标板烧录。未安装客户端时可使用[手册第 10.5 节](GUIDE.md#105-不接目标板也能做的连通性检查)的 Python 示例检查 EDAP 握手。

PC-DAP 采用 GPL-3.0-or-later，单独维护。固件包不包含上位机、厂商芯片 Pack 或 Flash 算法。再分发 Pack 前请核对厂商许可。
