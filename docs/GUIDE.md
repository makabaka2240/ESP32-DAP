# ESP32-S3 CMSIS-DAP：USB / Wi-Fi 调试器与串口桥

本项目的原创代码、配置与文档采用 [Apache-2.0](../LICENSE) 许可证；第三方代码的来源与许可见 [第三方说明](../THIRD_PARTY_NOTICES.md)。

本项目将 **ESP32-S3** 用作外部微控制器的 **SWD 下载、调试探针**，并提供 **USB 转串口、Wi-Fi 转串口和网页配网**功能。

你可以用它给支持 SWD 的目标芯片下载程序、单步调试、查看目标串口日志。通过 USB 使用时，电脑识别到 CMSIS-DAP HID 调试接口和 CDC 虚拟串口；通过 Wi-Fi 使用时，设备提供自定义 EDAP 调试服务和 RFC2217 串口服务。

**第一次使用建议先完成“USB 固件烧录 → USB 串口回环 → USB SWD 连接”，再尝试无线功能。**

> 本文依据当前仓库源码与配置编写。USB 调试实际采用 HID 传输；当前固件并未实现 CMSIS-DAP v2 USB Bulk 接口。无线 EDAP 是本项目自定义协议，仓库当前只包含设备端固件，没有附带可直接接入 IDE 的电脑端 EDAP 适配器。

> **默认只启用 USB。** 第 8～11 节中的网络功能需自行编译开启。请先阅读 [安全说明](../SECURITY.md)。回到 [项目首页](../README.md)。

## 目录

- [1. 功能与使用范围](#1-功能与使用范围)
- [2. 快速开始](#2-快速开始)
- [3. 硬件准备与接线](#3-硬件准备与接线)
- [4. 安装开发环境](#4-安装开发环境)
- [5. 编译与烧录探针固件](#5-编译与烧录探针固件)
- [6. 使用 USB SWD 下载与调试](#6-使用-usb-swd-下载与调试)
- [7. 使用 USB 串口](#7-使用-usb-串口)
- [8. Wi-Fi 配网与网络访问](#8-wi-fi-配网与网络访问)
- [9. 使用 RFC2217 无线串口](#9-使用-rfc2217-无线串口)
- [10. 使用 EDAP 无线调试接口](#10-使用-edap-无线调试接口)
- [11. 网页与 HTTP API](#11-网页与-http-api)
- [12. 多接口同时使用的规则](#12-多接口同时使用的规则)
- [13. 工程结构与二次开发](#13-工程结构与二次开发)
- [14. 常见问题与排查](#14-常见问题与排查)
- [15. 验收方法与验证范围](#15-验收方法与验证范围)
- [16. 开源发布与贡献](#16-开源发布与贡献)

## 1. 功能与使用范围

### 1.1 已有功能

| 功能 | 电脑侧入口 | 用途 / 条件 |
| --- | --- | --- |
| USB CMSIS-DAP | USB HID，64 字节 DAP 包 | 通过支持 CMSIS-DAP HID 的工具进行 SWD 下载、调试 |
| USB 串口桥 | USB CDC ACM 虚拟串口 | 将电脑串口数据转发到 ESP32-S3 的 UART1 |
| 网页配网 | HTTP，TCP `80` | 扫描 Wi-Fi、提交路由器账号、查看联网状态 |
| 常驻配网热点 | `ESP32-DAP-Setup` | 直接连接设备；接入路由器后热点仍保持开启 |
| 无线 SWD 服务 | EDAP，TCP `3240` | 自定义封包、CRC32、会话、序号与心跳；需要电脑端适配 |
| 无线串口桥 | RFC2217，TCP `2217` | 使用支持 RFC2217 的串口客户端，如 pySerial |
| 会话互斥 | 固件内部管理 | USB / TCP 独占 SWD；USB 串口打开时优先使用 UART |

### 1.2 当前边界

- **目标接口为 SWD**：当前关闭 JTAG、SWO 跟踪和 CMSIS-DAP UART 命令扩展；独立的 CDC / RFC2217 串口桥仍可使用。
- **目标支持取决于电脑工具**：探针提供 SWD 命令传输，具体芯片的 Flash 算法、内存布局和调试支持由 OpenOCD、IDE 等提供。支持 SWD 不等于已经验证所有芯片。
- **无线调试需要适配**：将 IDE 的地址填成 `IP:3240` 不能自动接入；该端口不是 USB/IP、GDB Server 或 OpenOCD TCL 服务。
- **USB 串口与无线串口共用同一个 UART1**，不能作为两路独立硬件串口使用。
- 当前没有实现 U 盘拖拽下载、网页上传固件、OTA 升级、物理 DTR / RTS 自动下载控制，也没有在应用中注册 mDNS 服务。
- 仓库当前提供固件源码，未包含硬件原理图、PCB、电脑端 EDAP 适配器或完整硬件兼容性清单。

### 1.3 工作关系

```text
电脑                                      ESP32-S3 探针                 目标板
支持 CMSIS-DAP HID 的工具 ─── USB HID ───┐
                                       ├── CMSIS-DAP 执行器 ── SWD ── 目标 MCU
EDAP 适配程序 ─────── Wi-Fi / TCP 3240 ──┘

串口工具 ────────────────── USB CDC ───┐
                                       ├── UART1 TX / RX ──────────── 目标 UART
RFC2217 客户端 ────── Wi-Fi / TCP 2217 ──┘

浏览器 ────────────── Wi-Fi / HTTP 80 ───── 配网与联网状态
```

## 2. 快速开始

已具备 ESP-IDF 环境时，可以按下列顺序上手；首次安装环境请从第 4 节开始。

1. 准备 ESP32-S3 开发板、USB 数据线和支持 SWD 的目标板。当前配置按 **16 MiB Flash + Octal PSRAM** 设置，硬件不匹配时先按第 5.1 节调整。
2. 在 ESP-IDF 终端进入工程根目录，执行 `idf.py build`。
3. 选择 ESP32-S3 的下载串口，执行 `idf.py -p /dev/ttyACM0 flash`；Windows 将端口替换为实际的 `COMx`。
4. 将电脑连接到 ESP32-S3 的**原生 USB OTG 接口**，确认出现 CMSIS-DAP HID 设备和 CDC 虚拟串口。
5. 断开目标板，用跳线短接 GPIO17 与 GPIO18，打开 CDC 串口，设为 `115200 / 8N1`、启用 DTR、关闭本地回显，确认发送文本能原样返回。
6. 去掉回环跳线，按第 3 节连接目标板的 SWCLK、SWDIO、GND，建议同时连接 NRST；给目标板供电。
7. 按第 6 节配置 OpenOCD 或 IDE，选择 **CMSIS-DAP、SWD、HID 后端**，先用 `1000 kHz` 尝试连接。
8. 按第 8 节启用无线并重新烧录后，用自设密码连接热点 `ESP32-DAP-Setup`，浏览器打开 **http://192.168.4.1/**。可直接使用该热点，也可提交路由器账号后改用设备的 STA IP。

其中有两种“烧录”，请分清操作对象：

| 操作 | 写入哪块芯片 | 使用什么工具 |
| --- | --- | --- |
| 烧录本工程固件 | 作为探针的 ESP32-S3 | ESP-IDF / esptool，通过 ESP32-S3 下载接口 |
| 用探针烧录目标程序 | 外部目标 MCU | OpenOCD / IDE，通过 GPIO15、GPIO16 的 SWD |

## 3. 硬件准备与接线

### 3.1 所需材料

| 材料 | 要求 |
| --- | --- |
| ESP32-S3 开发板或自制板 | 引出原生 USB OTG、GPIO6、15、16、17、18；Flash / PSRAM 与配置一致 |
| USB 数据线 | 必须支持数据传输 |
| 目标板 | 支持 SWD，且电平与 ESP32-S3 的 3.3 V GPIO 兼容 |
| 杜邦线或调试线 | 尽量短；SWD 至少连接 SWCLK、SWDIO、GND |
| 目标板电源 | 由目标板自身或合适的电源提供 |
| 可选 USB 转 UART 模块 | 便于烧录探针、查看 UART0 日志；必须使用兼容的逻辑电平 |

### 3.2 引脚表

以下均为 **ESP32-S3 GPIO 编号**，不是排针的物理脚位编号。

| 探针信号 | ESP32-S3 引脚 | 连接目标板 | 说明 |
| --- | --- | --- | --- |
| SWCLK | GPIO15 | SWCLK / SWCK | SWD 时钟 |
| SWDIO | GPIO16 | SWDIO | SWD 双向数据 |
| nRESET | GPIO6 | NRST / RESETn | 低有效复位；固件按开漏方式拉低、释放 |
| UART TX | GPIO17 | 目标 UART RX | 探针发送，目标接收 |
| UART RX | GPIO18 | 目标 UART TX | 探针接收，目标发送 |
| GND | GND | GND | 必须共地 |
| 原生 USB D− | GPIO19 | USB 接口 D− | 连接电脑，不接目标 SWD |
| 原生 USB D+ | GPIO20 | USB 接口 D+ | 连接电脑，不接目标 SWD |

SWD 接线示意：

```text
ESP32-S3 探针                     目标 MCU
GPIO15  SWCLK  ------------------ SWCLK
GPIO16  SWDIO  ------------------ SWDIO
GPIO6   nRESET ------------------ NRST      （建议连接）
GND            ------------------ GND

GPIO17  TX     -----------------> UART RX   （需要串口时连接）
GPIO18  RX     <----------------- UART TX   （需要串口时连接）
```

**接线注意：**

- ESP32-S3 GPIO 使用 3.3 V 逻辑，不能直接接 5 V UART、RS-232 或 RS-485 信号；需要对应的电平转换或收发器。
- 当前固件没有实现目标电压检测 / VTref 自适应。使用其他目标电压时，应由硬件完成合适的双向电平转换。
- 固件没有定义受控的目标板供电功能。不要根据排针上的 `3V3` / `5V` 字样就把两块板的电源直接并联；先确认硬件设计和供电方式。
- GPIO6 的复位输出为开漏释放，目标 NRST 应具有合适的上拉。是否可以不接 NRST，取决于目标与电脑工具的复位策略。
- 修改 SWD 引脚时，要同时检查 `board/dap_board.h` 和 `config/DAP_config.h`，两处当前存在重复定义。

### 3.3 分清开发板上的两个 USB 接口

部分开发板同时带有 `UART` 和 `USB` 接口，具体名称以开发板原理图为准。

- **USB 转 UART 接口**：通常连接板载 CH340、CP210x 等，用于下载 ESP32-S3 固件及读取 UART0 日志。
- **ESP32-S3 原生 USB OTG 接口**：连接 GPIO19 / GPIO20，本工程运行后从这里提供 CMSIS-DAP HID 和 CDC 串口。

若只连接到板载 USB 转 UART 芯片，电脑不会看到本工程的 CMSIS-DAP 设备。只有一个原生 USB 接口的板子，也可以通过 ROM 下载模式烧录；应用启动后同一接口会重新枚举为本工程的复合设备。

## 4. 安装开发环境

### 4.1 推荐版本与依赖

建议使用 **ESP-IDF v5.5.4**。`dependencies.lock` 记录的 IDF 版本为 `5.5.4`，当前组件锁定版本如下：

| 组件 | 锁定版本 | 用途 |
| --- | --- | --- |
| `espressif/tinyusb` | `0.21.0~1` | 原生 USB HID / CDC |
| `igrr/rfc2217-server` | `0.4.0` | RFC2217 协议服务 |
| `espressif/mdns` | `1.13.1` | 当前列为构建依赖；应用尚未发布 mDNS 服务 |

`main/idf_component.yml` 声明的范围为 `>=5.5.4,<5.6.0`。自动构建固定使用 v5.5.4，其他补丁版本尚未验证。

初次配置需要访问 ESP-IDF 工具下载源和 [Espressif Component Registry](https://components.espressif.com/)，Component Manager 会依据清单和锁文件获取 `managed_components/`。

### 4.2 Windows

1. 按 [ESP-IDF 官方入门文档](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/get-started/index.html) 安装 v5.5.4 及 ESP32-S3 工具链。
2. 打开该版本对应的 ESP-IDF 终端；也可以使用已配置好同版本环境的 VS Code ESP-IDF 扩展。
3. 下载仓库 ZIP 并解压，或克隆仓库，进入包含顶层 `CMakeLists.txt` 的目录。
4. 执行 `idf.py --version`，确认当前版本。

建议初次构建使用较短、无空格的路径，例如 `C:\projects\ESP32-DAP`，减少工具链路径问题。本文中的 `/dev/ttyACM0`、`/dev/ttyUSB0` 均需替换成实际 `COM` 端口，例如 `COM7`。

### 4.3 Linux / macOS

先按官方文档安装系统依赖，再安装 ESP-IDF。以下为 Bash / Zsh 的示例安装路径：

```bash
mkdir -p "$HOME/esp"
cd "$HOME/esp"
git clone --recursive --branch v5.5.4 https://github.com/espressif/esp-idf.git esp-idf-v5.5.4
cd esp-idf-v5.5.4
./install.sh esp32s3
. ./export.sh
idf.py --version
```

安装完成后，每次打开新终端需重新载入环境：

```bash
. "$HOME/esp/esp-idf-v5.5.4/export.sh"
```

若提示 IDF Python 虚拟环境不存在或依赖检查失败，请用 ESP-IDF 支持的 Python 版本重新执行安装步骤，再载入环境。不要混用不同 IDF 版本的 Python 环境、工具链和缓存。

Linux 还需具备下载串口和 HID 设备访问权限；串口组权限与 USB HID 权限是两项独立配置，见第 14 节。

## 5. 编译与烧录探针固件

### 5.1 检查配置是否匹配硬件

从 `sdkconfig.defaults` 生成的配置采用以下主要设置：

| 设置 | 当前值 | 换板时需要注意 |
| --- | --- | --- |
| 芯片 | `esp32s3` | 不可直接替换成普通 ESP32 / ESP32-C3 |
| CPU | `240 MHz` | SWD 时序配置中的 `CPU_CLOCK` 也是 `240000000` |
| Flash 容量 | `16 MB` | 自定义分区表一直使用到 16 MiB 地址边界 |
| Flash 频率 | `80 MHz` | 按模块规格设置 |
| PSRAM | 开启，Octal，`80 MHz` | 未发现 PSRAM 时当前配置不会忽略错误 |
| 分区表 | `partitions-16MiB.csv` | 小容量 Flash 必须重新调整 |
| FreeRTOS Tick | `1000 Hz` | 保持与毫秒级任务调度设置一致 |
| 控制台 | UART0，`115200` | 与目标串口桥 UART1 区分 |

仓库提供由 ESP-IDF v5.5.4 导出的 `sdkconfig.defaults`，包含 ESP32-S3、16 MiB Flash、Octal PSRAM、分区表、240 MHz CPU 和 1000 Hz Tick 等默认配置。本机生成的 `sdkconfig` 不纳入版本管理。

- 首次克隆且没有 `sdkconfig`：直接执行 `idf.py build`，ESP-IDF 会读取默认配置并生成本机配置。
- 已有 `sdkconfig`：构建继续使用本机配置；`sdkconfig.defaults` 的更新不会覆盖已有配置。
- 板型与上表不同：先运行 `idf.py menuconfig`，按实际硬件调整后再构建。

如需从仓库默认值重新生成配置，可先将现有 `sdkconfig` 移出工程备份，再使用新构建目录执行 `idf.py -B build_fresh build`。需要手动重新选择目标时可执行：

```bash
idf.py set-target esp32s3
idf.py menuconfig
```

`menuconfig` 中重点检查 `Serial flasher config`、`Partition Table`、`Component config → ESP PSRAM`、CPU 频率和 FreeRTOS Tick rate。可以使用搜索功能按配置项名称定位。

如果没有 PSRAM，应关闭 PSRAM 支持后重新构建并验证；如果只有 4 / 8 MiB Flash，应同时修改 Flash 容量和分区表。当前分区表不能直接用于容量更小的硬件。不要只改 Flash 容量而保留原分区表。

> `idf.py set-target` 会重建目标相关配置。已经调整好的工程再次执行该命令前，应先备份自己的配置。

### 5.2 构建

在工程根目录执行：

```bash
idf.py build
```

构建成功后，默认输出到 `build/`。顶层 CMake 项目名当前是 `esp32_dap`，因此应用文件名为：

| 文件 | 含义 |
| --- | --- |
| `build/esp32_dap.bin` | 探针应用固件 |
| `build/esp32_dap.elf` | 探针 ELF 文件，供分析或调试探针本身 |
| `build/bootloader/bootloader.bin` | ESP32-S3 二级引导程序 |
| `build/partition_table/partition-table.bin` | 分区表 |
| `build/flash_args` | ESP-IDF 生成的烧录参数 |

如果移动过工程目录，旧 `build/` 可能保存绝对路径。优先用新构建目录验证：

```bash
idf.py -B build_fresh build
```

使用新目录烧录时，也必须带上 `-B build_fresh`。`idf.py fullclean` 只清理本地构建结果，不会擦除设备 Flash。

### 5.3 让 ESP32-S3 进入下载模式

若开发板支持自动下载，可直接执行下一节命令。无法连接时，常见手动方式为：

1. 按住 `BOOT`，即让 GPIO0 为低。
2. 按一下并释放 `RESET / EN`。
3. 松开 `BOOT`，查看电脑新出现的下载端口。
4. 选择该端口烧录。

具体按键和上电顺序以开发板说明为准。固件运行后的 CDC 端口用于**目标串口桥**，不能默认当作正在等待 esptool 的下载端口；需要时重新进入 ROM 下载模式。

### 5.4 烧录

Linux 示例，实际端口可能是 `/dev/ttyACM0` 或 `/dev/ttyUSB0`：

```bash
idf.py -p /dev/ttyACM0 flash
```

Windows 示例：

```powershell
idf.py -p COM7 flash
```

`idf.py flash` 会按生成的参数写入引导程序、分区表和应用，适合首次烧录。不要只把 `esp32_dap.bin` 写到地址 `0x0`。

烧录完成后重启 ESP32-S3，切换 / 重连到原生 USB OTG 接口。USB 设备重新枚举时，串口名称可能改变。

### 5.5 查看启动日志

当前主要日志走 UART0，默认 `115200`。有板载 USB 转 UART 接口时，在其端口上运行：

```bash
idf.py -p /dev/ttyUSB0 monitor
```

按 `Ctrl+]` 退出。也可以在同一个 UART0 下载端口上使用 `idf.py -p /dev/ttyUSB0 flash monitor`。

**原生 USB 上出现的 `Target UART Bridge` 是目标 UART1 的桥接端口，不是探针日志控制台。** 配置中虽开启了 USB Serial/JTAG 次级控制台，但应用会使用原生 USB PHY 运行 TinyUSB，不能依赖同一个原生 USB 接口持续提供 Serial/JTAG 日志。

默认 USB 版初始化成功时会打印 `USB CMSIS-DAP and CDC initialized (Wi-Fi disabled)`。以下为自行启用无线后的日志示例，实际时间戳与顺序可能不同：

```text
UART1 initialized: TX=17, RX=18, baud=115200, 8N1
HTTP Server 已启动，端口 80
Listening on port 3240
RFC2217 UART app started, port=2217
USB CMSIS-DAP, wireless EDAP and RFC2217 initialized
Persistent AP confirmed
```

初始化完成不代表已连接路由器；热点启动事件确认与实际无线可发现性，也需通过电脑 / 手机验证。

## 6. 使用 USB SWD 下载与调试

### 6.1 先确认电脑识别到探针

原生 USB 连接成功后，默认身份为：

| 项目 | 当前值 |
| --- | --- |
| VID / PID | `0xCAFE / 0x4001` |
| USB 产品名 | `ESP32-S3 CMSIS-DAP` |
| HID 接口字符串 | `CMSIS-DAP HID` |
| CDC 接口字符串 | `Target UART Bridge` |
| 序列号 | `ESP32S3-` 加设备 eFuse MAC 的 12 位十六进制字符串 |
| 产品固件版本（DAP_Info 0x09） | `0.1.0`，由 `version.txt` 提供 |
| CMSIS-DAP 协议版本（DAP_Info 0x04） | `2.1.0`，不表示支持 USB Bulk |
| DAP 包大小 / 包数量 | `64` 字节 / `1` |

Linux 可用 `lsusb -d cafe:4001` 辅助确认；Windows 可在设备管理器中检查 HID 和串口设备。HID 通常使用系统驱动，现代系统的 CDC ACM 通常也有内置驱动。不要为了连接调试器，盲目把整个复合设备或 HID 接口替换成 WinUSB。

### 6.2 OpenOCD 示例：连接 STM32F1

以下以 **STM32F1** 为例展示操作方法，不表示当前已完成该系列所有型号的实测。先安装支持 CMSIS-DAP HID 的 OpenOCD，并确认目标型号对应的配置脚本存在。

在电脑新建 `esp32-dap-stm32f1.cfg`：

```tcl
adapter driver cmsis-dap
cmsis-dap backend hid
cmsis-dap vid_pid 0xcafe 0x4001

transport select swd
adapter speed 1000

source [find target/stm32f1x.cfg]
```

然后执行：

```bash
openocd -f esp32-dap-stm32f1.cfg
```

正常情况下，OpenOCD 应识别探针、读取 SWD / 目标信息，并启动 GDB 服务。默认 GDB 端口通常为本机 `3333`，以实际 OpenOCD 输出为准。

- 其他目标芯片要替换 `target/stm32f1x.cfg`，使用 OpenOCD 对应芯片脚本。
- `adapter speed` 的单位是 **kHz**；`1000` 表示请求 1 MHz。该固件以软件 GPIO 产生 SWD，实际波形频率和吞吐应以测量为准。
- 接线较长或连接不稳定时，先尝试 `adapter speed 100` 或 `500`。
- 只有 NRST 已正确连接、且目标需要硬件复位时，再根据目标脚本设置如 `reset_config srst_only srst_nogate` 等复位策略。
- 若 OpenOCD 提示不认识 `cmsis-dap backend hid`，应检查所用 OpenOCD 版本与编译选项；不要改选 Bulk 后端规避 HID 支持问题。

### 6.3 给目标 MCU 下载程序

假设你已经为**目标 MCU** 编译了 `target_firmware.elf`，并在该文件所在目录执行：

```bash
openocd -f esp32-dap-stm32f1.cfg -c "program target_firmware.elf verify reset exit"
```

该命令会写入目标 Flash、校验、复位并退出。这里的 `target_firmware.elf` 是目标程序，**不能替换为本工程的 `build/esp32_dap.elf`**。

如果目标程序是 `.bin`，还需要提供正确的目标 Flash 起始地址。不要把某一芯片的地址直接套用到其他型号；优先使用包含地址信息的 ELF 文件。

### 6.4 单步调试

保持 OpenOCD 运行，使用与目标芯片匹配的 GDB，例如 Arm 目标常用的 `arm-none-eabi-gdb`：

```bash
arm-none-eabi-gdb target_firmware.elf
```

在 GDB 中执行：

```gdb
target extended-remote localhost:3333
monitor reset halt
break main
continue
```

如果程序尚未写入，可根据目标情况执行 `load`。断点、单步等功能还受目标调试资源、程序优化级别和读写保护状态影响。

### 6.5 在 Keil 等 IDE 中使用

以支持 CMSIS-DAP 的 IDE 为例：

1. 在目标工程中选对具体 MCU 和下载算法。
2. 将调试器选择为 `CMSIS-DAP` 或 `CMSIS-DAP Debugger`。
3. 在探针列表中选择本设备；有多个探针时按序列号区分。
4. 接口选择 **SWD**，先设置较低时钟，例如 `1 MHz`。
5. 按实际接线选择软件复位或 NRST 硬件复位。
6. 执行连接、下载或进入调试。

不同 IDE 版本的菜单和 HID 支持不同，以实际工具为准。下载完成但其他软件无法连接时，应先退出仍占用探针的调试会话。

## 7. 使用 USB 串口

### 7.1 正常连接目标板

1. 将 GPIO17 接目标 RX，GPIO18 接目标 TX，GND 接目标 GND。
2. 用电脑串口工具打开 `Target UART Bridge` 对应端口。
3. 设置目标实际使用的串口参数，默认 `115200 / 8N1`，关闭流控。
4. **使能 DTR**。本固件以 DTR 和 USB 就绪状态判断 CDC 串口是否已打开。
5. 发送数据或读取目标板输出。

USB CDC 支持把电脑设置的波特率、5～8 数据位、无 / 奇 / 偶校验、1 / 1.5 / 2 停止位同步给 UART1；具体参数组合仍需硬件和目标设备支持。Mark / Space 校验不在当前实现范围内。

DTR 在这里用作“打开串口”的状态标志，没有连接成目标板的物理 DTR 引脚，也不会因此自动复位目标。

### 7.2 回环测试

先断开目标板，再将探针 **GPIO17 与 GPIO18 短接**。电脑串口工具关闭本地回显，发送 `hello` 应收到相同内容。

也可用 pySerial 验证。以下脚本保存为电脑上的 `uart_loopback.py`；需要先安装依赖：

```bash
python -m pip install pyserial
```

```python
import time
import serial

PORT = "COM7"  # Linux 可改为 /dev/ttyACM0；选择 Target UART Bridge
message = b"ESP32-DAP UART loopback\r\n"

with serial.Serial(PORT, 115200, timeout=2, write_timeout=2) as uart:
    uart.dtr = True
    time.sleep(0.2)
    uart.reset_input_buffer()
    uart.write(message)
    uart.flush()
    received = uart.read(len(message))
    print("发送:", message)
    print("接收:", received)
    assert received == message, "回环失败：检查端口、DTR 和 GPIO17/18 跳线"
```

执行 `python uart_loopback.py`。测试完成后取下短接线，再连接目标板。

## 8. Wi-Fi 配网与网络访问

**无线功能默认关闭。** 使用预编译 USB 版或升级旧工程后，找不到热点属于正常现象。需要无线时，先在可信、隔离的测试网络中完成以下准备。

1. 在 ESP-IDF 终端运行 `idf.py menuconfig`，进入 **ESP32-DAP**，勾选 **Enable Wi-Fi, HTTP setup, EDAP and RFC2217**。
2. 设置热点名（1～32 字节）和独立 WPA2 密码（8～63 字节，建议使用长随机可打印 ASCII 字符串）。密码留空会导致构建失败。此处设置探针热点密码，路由器密码在网页中单独输入。
3. 保存退出，执行 `idf.py build`，再用 `idf.py -p /dev/ttyACM0 flash` 烧录（替换实际端口）。热点密码会进入本机配置和固件，请勿分享。关闭该开关并重烧可恢复仅 USB 模式。
4. 旧版保存的路由器凭据可能仍在 NVS。启用无线后设备会自动尝试重连，必要时先按第 8.4 节处理。

### 8.1 方式一：直接连接设备热点

ESP32-S3 启动后会请求进入 AP+STA 模式并开启热点：

| 项目 | 默认值 |
| --- | --- |
| 热点名称 | `ESP32-DAP-Setup` |
| 热点密码 | 本机 menuconfig 中设置的 WPA2 密码，无通用默认密码 |
| AP 地址 | 默认 `192.168.4.1` |
| 网页入口 | `http://192.168.4.1/` |
| 热点客户端上限 | `4` |

电脑或手机连接该热点后，可以直接访问配网页面和网络服务，不必先接入路由器。该热点用于连接探针，不提供互联网接入；系统提示“无互联网”时，应保持连接。

固件没有实现强制门户跳转，若系统没有弹出页面，请手动输入完整的 `http://192.168.4.1/`。

以下配网页面从固件内嵌 HTML 离线渲染，展示初始界面，未连接真实设备。

![配网页面预览](images/wifi-config.png)

### 8.2 方式二：让设备接入路由器

1. 先连接设备热点并打开配网页面。
2. 点击“扫描 Wi-Fi”，选择目标网络；也可以手动输入 SSID。
3. 输入密码，点击“保存并连接”。
4. 等待设备状态显示 `connected`，并记录页面中的 **STA IP**。
5. 让电脑连接同一路由器，通过 `http://设备的STA_IP/` 访问网页，或使用该 IP 访问 `2217` / `3240`。

页面每 3 秒刷新一次状态，也可以手动刷新。提交成功只表示配置请求已收到，**只有连接成功并取得 IP 后，新账号才会保存到 NVS**。

SSID 按字节限制为 1～32 字节；密码允许空字符串用于开放网络，非空时长度需为 8～64 字节，并满足实际 Wi-Fi 认证要求。中文等多字节字符需要按编码后的字节数计算。网页表单提交不代表支持企业级 EAP 账号认证。

### 8.3 自动重连与热点行为

- 没有保存账号：保持热点，等待配网或直接使用热点。
- 有保存账号：热点确认启动后尝试连接路由器。
- 已保存网络断开：持续自动重连，退避等待从 3 秒逐步增加，最多 15 秒。
- 新提交账号连接失败：首次尝试后最多再重试 5 次；仍失败则保留热点，等待重新提交。失败的新账号不会覆盖已保存账号。
- STA 连接成功后：**热点继续开启**。
- AP 启动确认失败：管理任务会重试；首次一轮最多 3 次，每次确认超时 5 秒，轮间退避 30 秒。

ESP32-S3 仅支持 2.4 GHz Wi-Fi。AP 与 STA 共用无线信道，STA 接入路由器后热点会跟随路由器信道，直连热点的客户端可能短暂断开并重新连接。调试或持续串口传输过程中，尽量避免反复扫描、切换路由器账号。

### 8.4 如何修改或清除配网

更换路由器时，重新连接常驻热点并提交新账号即可。网页当前没有“忘记网络”按钮，也没有绑定物理恢复出厂按键。

开发者可调用 `wifi_storage_clear()` 清除保存的账号。需要彻底擦除设备时，可在下载模式执行以下命令，**这会擦除整个 Flash，包括固件和已保存数据，随后必须重新烧录**：

```bash
idf.py -p /dev/ttyACM0 erase-flash
idf.py -p /dev/ttyACM0 flash
```

通常只更新应用不会清空原来的 Wi-Fi 配置，因此“重新烧录后仍记得旧网络”属于正常现象。

### 8.5 网络使用范围

HTTP 配网接口、EDAP 和 RFC2217 当前均未实现应用层身份认证或 TLS。能访问设备网络接口的客户端可以提交配网、请求调试或使用串口。请在可信局域网内使用，并为每台设备设置独立热点密码；不要直接将这些端口映射到公网。

## 9. 使用 RFC2217 无线串口

### 9.1 连接条件

- 电脑与设备之间网络可达：直连热点时用 `192.168.4.1`，连接路由器时用 STA IP。
- 目标 UART 接线正确，目标已供电。
- 关闭电脑上打开的 **USB CDC 串口**，或清除其 DTR。仅插着 USB 线、仅使用 HID 调试不影响无线串口。
- 客户端选择 RFC2217；普通 TCP 文本工具不能代替完整 RFC2217 协商。

### 9.2 用 pySerial 打开无线串口

安装 pySerial 后执行：

```bash
python -m serial.tools.miniterm "rfc2217://192.168.4.1:2217" 115200
```

将 IP 替换为设备实际地址。默认使用 `8N1`，不启用 RTS/CTS 或 XON/XOFF；按 `Ctrl+]` 退出 miniterm。

Python 示例：

```python
import serial

with serial.serial_for_url(
    "rfc2217://192.168.4.1:2217",
    baudrate=115200,
    bytesize=serial.EIGHTBITS,
    parity=serial.PARITY_NONE,
    stopbits=serial.STOPBITS_ONE,
    timeout=2,
) as uart:
    uart.write(b"hello from Wi-Fi\r\n")
    print(uart.read(128))
```

可以先短接 GPIO17 / GPIO18 做无线回环，再接目标设备。

### 9.3 当前串口控制能力

| 项目 | RFC2217 当前行为 |
| --- | --- |
| 波特率 | 可由客户端设置；以 UART 驱动接受结果为准 |
| 数据位、校验、停止位 | 物理 UART 使用 **8N1**；当前不支持通过 RFC2217 改成其他格式 |
| DTR / RTS | 只记录逻辑状态，没有物理输出引脚，不控制目标复位 / BOOT |
| 硬件 / 软件流控 | 不支持，使用无流控 |
| BREAK | 未实现，回复未置位状态 |
| 清空 RX | 清空 UART 接收缓存 |
| 清空 TX 请求 | 当前实现等待 UART 发送完成，不是强制中止已排队字节 |
| 客户端数量 | 当前服务按单客户端使用 |

所用 RFC2217 组件可能对数据位、校验和停止位请求返回接受，但应用没有把这些请求应用到硬件，**请在客户端始终使用 8N1**。

UART → 网络发送采用 `16 × 128` 字节包的队列。网络拥塞或持续高速输出可能导致队列满并丢包，日志中会出现 `Network UART TX queue full`。需要可靠文件传输时，应在上层协议实现确认与重传。

## 10. 使用 EDAP 无线调试接口

### 10.1 普通使用者需要知道什么

设备在 TCP `3240` 提供 EDAP 服务，服务将网络中的 CMSIS-DAP 命令交给与 USB 共用的 DAP 执行器。

**本仓库只提供设备端，配套 PC-DAP 的使用方式见 [上位机说明](PC_DAP.md)。** 因此本节提供协议说明与连通性检查，不能仅依靠这里的 IP / 端口直接让原生 Keil、OpenOCD 或 GDB 完成无线下载。实现无线下载需要在电脑侧把工具的 DAP 调用转换为下面的 EDAP 交互，并处理会话、序号、重传和心跳。

即使端口号与 USB/IP 常用端口相同，这里也不是 USB/IP 服务；不能用 `usbip attach` 连接。

### 10.2 连接与会话顺序

```text
建立 TCP 连接
    ↓
HELLO（session_id = 0，无负载）
    ↓ HELLO_ACK 返回非零 session_id
ACQUIRE（申请独占 SWD）
    ↓ 成功 / BUSY
DAP_REQUEST → DAP_RESPONSE（按序号串行执行，可多次）
    ↓ 空闲期间发送 PING，收到 PONG
RELEASE（释放 SWD）
    ↓
关闭连接
```

- 当前 EDAP 服务逐个处理 TCP 客户端；一个客户端占着连接时，后续客户端不会并行得到完整服务。
- USB 正在拥有 DAP 时，网络 `ACQUIRE` 返回 `BUSY`；释放 USB 调试会话后再尝试。
- Socket 收发超时为 **15 秒**。空闲时建议每 5 秒发送一次 `PING`；TCP keepalive 不能替代 EDAP 心跳。
- 连接关闭、接收超时或发送失败时，固件会清理该 TCP 会话并释放其 DAP 所有权。
- `RELEASE` 后同一个连接可以再次申请，但 DAP 序号不会因此重新归 1；需要完全重建会话时应重新建立 TCP 连接并 HELLO。

### 10.3 帧结构

多字节整数均使用 **小端序**，单帧为：`20 字节头部 + payload + 4 字节 CRC32`，最大 `88` 字节。

| 偏移 | 长度 | 字段 | 含义 |
| --- | --- | --- | --- |
| `0` | 4 | magic | ASCII `EDAP` |
| `4` | 1 | version | 当前为 `1` |
| `5` | 1 | type | 消息类型 |
| `6` | 1 | flags | 请求为 `0`；服务端响应为 `0x01` |
| `7` | 1 | header_size | 固定为 `20` |
| `8` | 4 | session_id | HELLO 使用 `0`，后续使用服务端分配值 |
| `12` | 4 | sequence | 请求序号；响应回显对应序号 |
| `16` | 2 | payload_len | 传输负载长度，最大 `64` |
| `18` | 2 | valid_len | 负载中的有效字节数，不大于 `payload_len` |
| `20` | 可变 | payload | 具体消息负载 |
| `20 + payload_len` | 4 | crc32 | 对完整头部和全部 payload 计算，不包含 CRC 字段本身 |

CRC 使用反射多项式 `0xEDB88320`，初始值与最终异或均为 `0xFFFFFFFF`，可使用 Python 的 `zlib.crc32(header + payload) & 0xffffffff` 得到同一结果。

### 10.4 消息类型与序号

| type | 消息 | 负载 / 返回值 |
| --- | --- | --- |
| `0x01` | HELLO | 请求负载为空、session 为 0；同一连接只握手一次 |
| `0x02` | HELLO_ACK | 当前负载为 `40 00 01 01`；前 2 字节为小端包大小 64 |
| `0x03` | ACQUIRE | 请求 / 成功响应均无负载；响应 flags 为 1 |
| `0x04` | RELEASE | 请求 / 成功响应均无负载 |
| `0x10` | DAP_REQUEST | `payload_len` 必须为 64；`valid_len` 为 1～64，其余字节建议补零 |
| `0x11` | DAP_RESPONSE | `payload_len` 为 64；按 `valid_len` 取出有效 DAP 响应 |
| `0x20` | PING | 无负载 |
| `0x21` | PONG | 无负载 |
| `0x7F` | ERROR | 2 字节小端错误码 |

首条 **DAP_REQUEST** 的序号必须为 `1`，每执行一条后递增，32 位回绕时跳过 `0`。HELLO、ACQUIRE、PING、RELEASE 不消耗 DAP 请求序号。

固件只缓存最近一条 DAP 请求的响应：若重传帧的序号与最近序号相同，且**整个请求帧的 CRC 相同**，直接返回缓存，避免重复执行；同序号但 CRC 不同或跳序会返回 `BAD_SEQUENCE`。电脑端应一问一答，并原样重传最近请求，不要据此实现多条并发流水线。

错误码：

| 值 | 名称 | 常见原因 |
| --- | --- | --- |
| `1` | BAD_FRAME | 消息类型或 flags 不合法 |
| `2` | BAD_CRC | 帧 CRC 不匹配 |
| `3` | BAD_STATE | 未握手、未申请或在错误状态执行操作 |
| `4` | BAD_SESSION | session_id 错误 |
| `5` | BAD_SEQUENCE | DAP 请求序号不符合预期或重传内容冲突 |
| `6` | BUSY | DAP 被其他来源占用 |
| `7` | BAD_PAYLOAD | 负载长度、有效长度或消息负载不正确 |
| `8` | INTERNAL | 执行器或内部操作失败 |

帧头无效时，服务端会直接关闭连接；CRC 错误时可以返回错误后继续接收。EDAP 成功传输不代表目标操作成功，电脑端还必须检查 CMSIS-DAP 响应内容。

### 10.5 不接目标板也能做的连通性检查

以下 Python 示例仅执行 HELLO 与 PING，不申请 SWD、不读写目标。保存为电脑上的 `edap_probe.py`，使用 Python 标准库即可运行：

```python
import socket
import struct
import zlib

HOST = "192.168.4.1"  # 或设备 STA IP
PORT = 3240
HEADER = struct.Struct("<4sBBBBIIHH")


def recv_exact(sock, size):
    data = bytearray()
    while len(data) < size:
        chunk = sock.recv(size - len(data))
        if not chunk:
            raise ConnectionError("设备已断开连接")
        data.extend(chunk)
    return bytes(data)


def send_frame(sock, msg_type, session_id, sequence):
    header = HEADER.pack(b"EDAP", 1, msg_type, 0, 20,
                         session_id, sequence, 0, 0)
    crc = zlib.crc32(header) & 0xffffffff
    sock.sendall(header + struct.pack("<I", crc))


def recv_frame(sock):
    header = recv_exact(sock, HEADER.size)
    magic, version, msg_type, flags, size, sid, seq, length, valid = HEADER.unpack(header)
    if (magic, version, flags, size) != (b"EDAP", 1, 1, 20):
        raise ValueError("响应头不合法")
    if not 0 <= valid <= length <= 64:
        raise ValueError("响应长度不合法")
    payload = recv_exact(sock, length)
    received_crc, = struct.unpack("<I", recv_exact(sock, 4))
    if received_crc != (zlib.crc32(header + payload) & 0xffffffff):
        raise ValueError("响应 CRC 不匹配")
    if msg_type == 0x7f:
        raise RuntimeError(f"EDAP 错误: {int.from_bytes(payload[:valid], 'little')}")
    return msg_type, sid, seq, payload[:valid]


with socket.create_connection((HOST, PORT), timeout=5) as sock:
    sock.settimeout(5)
    send_frame(sock, 0x01, 0, 0)  # HELLO
    msg_type, session_id, seq, capabilities = recv_frame(sock)
    if msg_type != 0x02 or seq != 0 or session_id == 0 or len(capabilities) != 4:
        raise RuntimeError("HELLO_ACK 不符合预期")
    packet_size, = struct.unpack("<H", capabilities[:2])
    print(f"HELLO 成功: session={session_id}, DAP 包大小={packet_size}")

    send_frame(sock, 0x20, session_id, 0)  # PING 不消耗 DAP 序号
    msg_type, sid, seq, payload = recv_frame(sock)
    if msg_type != 0x21 or sid != session_id or seq != 0 or payload:
        raise RuntimeError("PONG 不符合预期")
    print("PING/PONG 成功，EDAP 服务可达")
```

执行：

```bash
python edap_probe.py
```

这一步只验证 EDAP 握手与网络连通，不验证目标 SWD、Flash 下载或 IDE 适配。

## 11. 网页与 HTTP API

HTTP 服务默认监听 TCP `80`，在 AP / STA 可达地址上使用。网页直接嵌入固件的 `app/wifi_app/web_server.c`，不需要另外上传网页文件。

| 方法 | 路径 | 功能 |
| --- | --- | --- |
| GET | `/` | 中文配网页面 |
| GET | `/api/status` | Wi-Fi 管理状态 |
| GET | `/api/networks` | 扫描附近 Wi-Fi，最多返回 16 条记录 |
| POST | `/api/wifi` | 提交 SSID 与密码，异步连接 |

### 11.1 查询状态

```bash
curl http://192.168.4.1/api/status
```

示例响应，IP 仅为示意：

```json
{
  "ok": true,
  "state": "connected",
  "connected": true,
  "softap": true,
  "ip": "192.168.1.100",
  "reason": 0,
  "retry_count": 0
}
```

`state` 可能为 `initializing`、`disconnected`、`connecting`、`connected`、`provisioning` 或 `error`。`connected` 表示 STA 已取得 IP，`softap` 表示收到 AP 启动事件确认；`ip` 是 STA IP，不是 AP 的固定访问地址；`reason` 为记录的 Wi-Fi 断开原因码，应结合当前状态与日志理解。

### 11.2 扫描网络

```bash
curl http://192.168.4.1/api/networks
```

```json
{
  "ok": true,
  "networks": [
    {"ssid": "MyWiFi", "rssi": -48, "auth": true}
  ]
}
```

`auth` 表示网络是否需要认证，不是具体的加密类型。启动未确认、正在连接或错误状态下扫描可能返回 HTTP `409`，等待状态稳定后再试。

### 11.3 提交账号

请求体为 `application/x-www-form-urlencoded`，**不是 JSON**：

```bash
curl -X POST http://192.168.4.1/api/wifi \
  --data-urlencode 'ssid=MyWiFi' \
  --data-urlencode 'password=replace-with-your-password'
```

Windows PowerShell 建议明确使用 `curl.exe`。开放网络仍需提交 `password` 字段，值为空。请求体最大为 `384` 字节，URL 编码后的长度也计入限制。

成功响应：

```json
{"ok": true, "message": "credentials submitted"}
```

收到成功响应后继续轮询 `/api/status`，确认是否真正联网。错误响应一般为 `{"ok":false,"error":"..."}`，并附带对应 HTTP 状态码；连接失败不会通过这一次 POST 同步返回。

## 12. 多接口同时使用的规则

### 12.1 SWD：USB 与网络会话互斥

- 仅插入 USB、枚举设备不会自动占用 SWD。
- USB 工具执行需要所有权的 DAP 命令后，会拥有 SWD 会话，直到断开、释放或异常清理。
- 网络必须先 `ACQUIRE`，拥有后即使暂时没有命令，也保持独占。
- USB 与网络不能在两条命令之间交替控制同一个目标。
- 网络申请失败会收到 `BUSY`；USB HID 没有传输层 BUSY 状态，当前以 Invalid 响应表示无法执行。
- 切换调试工具前，先正常断开当前会话；仅停止单步但保留 IDE 调试连接，通常仍会占用探针。

### 12.2 UART：USB 打开优先

| 当前情况 | UART1 数据去向 |
| --- | --- |
| USB CDC 已就绪且 DTR 为高 | USB CDC；RFC2217 无法写 UART、改波特率或执行清空 |
| USB CDC 关闭，RFC2217 已连接 | RFC2217；恢复网络侧保存的波特率与 8N1 |
| 两侧都未打开 | 不保留为离线日志，后续读取可能被丢弃 |

USB 串口抢占期间，网络连接可以仍然存在，但并不意味着数据会排队等待以后补发。关闭 USB 串口后，网络恢复使用 UART；客户端如在抢占期间设置波特率失败，恢复后应重新设置。

切换串口来源、重新打开 USB 串口或改变格式时，固件会清理相应缓存，避免旧会话数据混入新会话。切换边界不保证字节连续性。

SWD 与 UART 使用不同的锁，因此可以一边通过 USB HID 调试，一边通过 USB CDC 或 RFC2217 看串口；具体负载下的性能仍需实测。

## 13. 工程结构与二次开发

### 13.1 目录说明

```text
.
├── CMakeLists.txt                 # 工程入口，project(esp32_dap)
├── README.md                      # 项目首页
├── version.txt                    # 应用与 DAP 产品版本
├── docs/                          # 本手册、接线图与发布说明
├── dependencies.lock              # 组件锁定版本
├── partitions-16MiB.csv            # 当前 16 MiB Flash 分区
├── sdkconfig                      # 本地配置；当前被 .gitignore 忽略
├── main/
│   ├── Kconfig.projbuild          # 无线开关和本机热点设置
│   ├── main.c                     # app_main，仅启动应用
│   ├── CMakeLists.txt             # 源文件、包含目录与组件依赖
│   ├── idf_component.yml          # Component Manager 依赖清单
│   └── tusb_config.h              # TinyUSB HID / CDC 配置
├── board/
│   ├── dap_board.*                # SWD GPIO 与复位
│   ├── uart_board.*               # UART1 驱动封装
│   ├── usb_board.h                # VID/PID 与 USB 字符串
│   ├── info_board.*               # MAC、序列号、版本字符串
│   └── target_board.h             # 板卡 / 目标信息结构
├── config/
│   ├── DAP_config.h               # DAP 能力、包大小、SWD 时序和引脚
│   ├── wifi_config.h              # 热点、重试与配网参数
│   └── usb_config.h               # 当前为空，非主要 USB 配置入口
├── app/
│   ├── app.*                      # 统一初始化、DAP 所有权、UART 分发
│   ├── README.md                  # 应用层与互斥实现说明
│   ├── dap_app/                   # DAP 命令校验与执行任务
│   ├── usb_app/                   # HID / CDC 应用
│   ├── remote_app/                # EDAP 服务与 RFC2217 应用
│   └── wifi_app/                  # Wi-Fi 管理状态机与网页
├── driver/
│   ├── cmsis_dap/                 # CMSIS-DAP 命令与 SWD 核心
│   ├── usb/                       # USB 描述符、HID / CDC 驱动
│   ├── tcp_dap/                   # EDAP 帧头与 CRC32
│   ├── rfc2217_uart/              # RFC2217 组件封装
│   └── wifi/                      # Wi-Fi 底层操作与 NVS 凭据存储
├── managed_components/            # 自动下载依赖，不应作为业务代码修改入口
└── build/                         # 自动生成的构建结果
```

### 13.2 初始化与数据流

`main/main.c` 调用 `app_init()` 后进入 `app_run()`：

1. 初始化 MAC / 设备信息，创建 DAP 互斥锁和执行器。
2. 初始化 USB HID、CDC、UART1 及回调。
3. 初始化 USB PHY 和 TinyUSB，启动 HID 任务。
4. 仅在启用无线时初始化网络栈、Wi-Fi 管理任务、HTTP、EDAP 和 RFC2217。
5. 启动 UART 接收与 USB CDC 处理任务。
6. 主循环持续处理 TinyUSB 事件。

传输模块通过 `app.h` 的统一接口申请、执行、释放 DAP，会话所有权不应被绕过。UART1 也只有 `app.c` 的接收任务读取，再按当前来源分发；新增传输通道时应保持这两项约束。

应用层细节见 [app/README.md](../app/README.md)。

### 13.3 常用修改入口

| 想修改的内容 | 文件 / 位置 | 注意事项 |
| --- | --- | --- |
| SWD / NRST 引脚 | `board/dap_board.h`、`config/DAP_config.h` | 同步两处定义，确认无引脚冲突 |
| 串口引脚与默认波特率 | `board/uart_board.h` | 当前 UART1、GPIO17 / 18 |
| USB 产品名、VID / PID | `board/usb_board.h` | 正式发布产品需使用适合自身的 USB 标识 |
| USB 接口与端点 | `driver/usb/tusb_descriptor.c`、`main/tusb_config.h` | 描述符、类数量与 TinyUSB 编译配置必须一致 |
| DAP 包大小 / 能力 / 时序 | `config/DAP_config.h` | 同时检查 HID 报告、缓存、EDAP 能力与电脑端协议 |
| CPU 频率 | `sdkconfig` 与 `config/DAP_config.h` | 修改 CPU 频率时同步 SWD 的 `CPU_CLOCK` |
| 产品版本 | `version.txt` | 产品固件版本取自 ESP-IDF 应用描述符 |
| 无线开关、热点名称与密码 | `idf.py menuconfig` → ESP32-DAP | 本机设置，禁止提交密码 |
| Wi-Fi 重试策略 | `config/wifi_config.h` | 状态机位于 `wifi_manager.c` |
| 配网页面 / API | `app/wifi_app/web_server.c` | HTML 嵌入 C 字符串，改后重新编译烧录 |
| EDAP 端口 / 超时 | `app/remote_app/tcp_dap_server.h` / `.c` | 默认 3240 / 15 秒，同步电脑端 |
| RFC2217 端口 | `app/remote_app/rfc2217_app.c` | 默认 2217 |
| Flash 分区 | `partitions-16MiB.csv`、`sdkconfig` | 同时检查硬件容量和旧数据迁移 |

### 13.4 当前分区表

| 名称 | 类型 | 偏移 | 大小 | 说明 |
| --- | --- | --- | --- | --- |
| `nvs` | data / nvs | `0x9000` | `0x6000`，24 KiB | 保存 Wi-Fi 凭据等 |
| `phy_init` | data / phy | `0xF000` | `0x1000`，4 KiB | PHY 数据分区 |
| `factory` | app / factory | `0x10000` | `0x1F0000`，1984 KiB | 当前唯一应用分区 |
| `vfs` | data / fat | `0x200000` | `0xA00000`，10 MiB | 预留，当前应用未挂载 |
| `storage` | data / spiffs | `0xC00000` | `0x400000`，4 MiB | 预留，当前应用未挂载 |

分区占到 `0x1000000`，即 16 MiB 边界。当前没有 OTA 分区，预留文件系统分区也不意味着已经实现网页文件管理。

## 14. 常见问题与排查

| 现象 | 优先检查 |
| --- | --- |
| `idf.py: command not found` | 是否打开正确 IDF 终端，是否载入对应版本 `export.sh` |
| IDF Python 虚拟环境不存在 | 用同一版本 IDF 支持的 Python 重新安装工具环境，避免系统 Python 升级后沿用失效环境 |
| 组件下载失败 | 网络 / 代理能否访问组件仓库；确认 `main/idf_component.yml` 与 `dependencies.lock` 完整 |
| CMake 报路径与缓存不一致 | 工程是否移动过；使用 `idf.py -B build_fresh build` 重新生成 |
| 提示分区超出 Flash | 是否使用 16 MiB Flash；容量与分区表是否同时调整 |
| 启动时 PSRAM 错误或反复重启 | 模块是否有 PSRAM，是否为 Octal、频率是否匹配；无 PSRAM 则先关闭相应配置 |
| esptool 一直连接失败 | 下载端口、BOOT / RESET 顺序、其他软件占用、数据线、自动下载电路 |
| 电脑只看到 CH340 / CP210x | 当前接的是 USB 转 UART 口，改接 GPIO19 / 20 对应的原生 USB |
| 找到 CDC 但调试器找不到 HID | 检查工具是否支持 CMSIS-DAP HID、HID 权限、是否选成了 Bulk 后端 |
| OpenOCD 无法读取目标 | 目标供电、共地、SWDIO / SWCLK 是否接反，目标脚本是否正确；降低 SWD 频率 |
| 原程序禁用了调试引脚 | 连接 NRST，并按目标工具说明尝试 connect-under-reset；确认是否有读写保护 |
| 网络 ACQUIRE 返回 BUSY | 退出 USB IDE / OpenOCD 当前调试会话，再重新申请 |
| USB 调试突然返回 Invalid | 检查是否有网络会话拥有 DAP，正常释放后重试 |
| USB 串口无收发 | 是否选对 Target UART Bridge、DTR 是否为高、TX/RX 是否交叉、参数是否一致 |
| USB 串口没有探针日志 | 该 CDC 是目标 UART1 桥；探针主要日志在 UART0 |
| RFC2217 连接后无数据 | 关闭 USB CDC；使用真正 RFC2217 客户端；检查目标波特率与 8N1 |
| 无线串口改成奇校验仍异常 | 当前网络侧只实现 8N1，不会把其他格式请求应用到硬件 |
| DTR / RTS 无法复位目标 | 网络控制线仅逻辑状态；当前没有物理自动复位 / BOOT 控制 |
| 找不到热点 | 先确认已按第 8 节启用无线并重烧，再检查启动日志、2.4 GHz 支持、供电与天线，等待 AP 重试；多设备同名时先只给一块上电 |
| 连热点后网页打不开 | 保持“无互联网”连接，手动输入 HTTP 地址；检查 VPN、代理、自动切网和 IP 分配 |
| 扫描 Wi-Fi 返回 409 | 正在初始化 / 连接，待状态稳定后重试 |
| 保存后始终不联网 | SSID / 密码、2.4 GHz、路由器 DHCP；看状态和 UART0 日志，提交成功不等于联网成功 |
| 路由器下访问不到设备 | IP 是否变化，访客网络 / AP 隔离是否阻止客户端互访 |
| EDAP 约 15 秒后断开 | 客户端空闲未发送应用层 PING |
| OpenOCD 连不上 `IP:3240` | EDAP 需要专门适配器，该端口不能直接作为 GDB / USB/IP 使用 |
| 大量串口输出丢失 | 是否有网络发送队列满日志；降低输出速率，改善 Wi-Fi，必要时增加上层重传 |
| 重烧后仍连接旧路由器 | NVS 未被擦除属于正常现象，可通过网页提交新账号 |

### Linux 权限示例

串口设备访问通常需加入发行版对应用户组，例如 `dialout`，重新登录后生效。HID 还需单独的 udev 权限。

桌面 Linux 可按发行版规则创建 `/etc/udev/rules.d/60-esp32-dap.rules`，示例内容：

```udev
SUBSYSTEM=="usb", ATTR{idVendor}=="cafe", ATTR{idProduct}=="4001", TAG+="uaccess"
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="cafe", ATTRS{idProduct}=="4001", TAG+="uaccess"
```

然后执行：

```bash
sudo udevadm control --reload-rules
sudo udevadm trigger
```

重新插拔设备。无桌面 / 无 logind 的系统可能需要改为按用户组授权；上述规则不会自动赋予所有 ESP32-S3 ROM 下载端口权限。

## 15. 验收方法与验证范围

建议为具体开发板记录以下结果，作为开源兼容性信息：

| 步骤 | 操作 | 通过标准 |
| --- | --- | --- |
| 1 | 使用记录的 IDF 版本全新构建 | 无构建错误，应用不超分区 |
| 2 | 烧录并重启探针 | 不循环重启，供电稳定 |
| 3 | 原生 USB 枚举 | 同时出现 CMSIS-DAP HID 和目标 CDC |
| 4 | USB UART 回环 | GPIO17 / 18 短接后数据一致，关闭本地回显 |
| 5 | USB SWD 连接 | 能识别指定目标芯片 |
| 6 | 目标下载 / 校验 / 调试 | 指定固件校验通过，能停在断点并继续执行 |
| 7 | 热点直连与网页 | 可发现热点、打开页面、查询状态 |
| 8 | STA 联网与重启恢复 | 取得 IP，重启后自动连接，热点仍可用 |
| 9 | 无线串口回环 | 关闭 CDC 后，RFC2217 数据一致 |
| 10 | EDAP 握手 | 第 10.5 节的 HELLO / PING 检查通过 |
| 11 | 接口切换 | DAP 会话可释放；USB 串口打开后优先，关闭后无线恢复 |

请在报告中记录开发板型号、Flash / PSRAM 型号与容量、操作系统、ESP-IDF / OpenOCD / IDE 版本、目标 MCU、接线长度和 SWD 频率。

`app/README.md` 记录了应用层使用主机替代接口测试的范围，但这不能替代实际 USB、Wi-Fi、UART 电气时序、目标芯片下载和长期稳定性测试。本文中的 OpenOCD、IDE 与脚本示例属于使用指导，尚不能作为全部硬件组合均已实测的声明。

## 16. 开源发布与贡献

### 16.1 许可证、默认配置与发布准备

已提供的开源基础文件：

- **许可证**：[LICENSE](../LICENSE) 为 Apache-2.0 全文，适用于本项目原创代码、配置与文档。第三方部分保留原有授权，见 [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md)。
- **默认配置**：`sdkconfig.defaults` 保存默认板型配置，`dependencies.lock` 锁定依赖版本。请先关闭无线再执行 `idf.py save-defconfig`，检查差异中没有凭据后再提交。
- **提交排除规则**：`.gitignore` 排除构建目录及备份、自动下载的依赖、本机 `sdkconfig`、编辑器设置、缓存和本地凭据；默认配置、依赖清单、锁文件及许可文件应提交。

发布前请核对 [发布指南](PUBLISH.md) 中的步骤，并检查以下内容。

1. **硬件资料**：板卡型号、原理图、接口标注和清晰接线照片；当前手册中的接线表以固件 GPIO 定义为准。
2. **验证记录**：已实际通过测试的目标芯片、电脑系统和工具版本，以及无线调试电脑端适配器的获取方式与版本（若后续提供）。
3. **发布包**：固件、烧录参数、依赖版本、变更记录及适用的第三方许可文件。不要发布包含个人 Wi-Fi 凭据的整片 Flash / NVS 镜像。

变更默认配置后应在没有本机 `sdkconfig` 的干净源码目录中构建，再进行实际硬件验证。`.gitignore` 不会移除已经被 Git 跟踪的文件，首次提交前仍应检查待上传清单。

### 16.2 提交问题或贡献代码

提交 Issue 时请包含复现步骤、预期 / 实际现象、完整错误日志和第 15 节列出的环境信息；日志中涉及私人 SSID 等内容可先脱敏。

贡献代码时，建议说明改动影响 USB、网络、SWD 或 UART 哪一部分，提供相应构建与硬件验证结果。涉及传输层的修改应特别检查断连清理、会话互斥和串口优先规则，避免同一目标被两个来源同时控制。

### 16.3 参考资料与致谢

- [ESP-IDF v5.5.4 ESP32-S3 文档](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/index.html)
- [ARM CMSIS-DAP](https://arm-software.github.io/CMSIS-DAP/latest/)
- [TinyUSB](https://github.com/hathach/tinyusb)
- [RFC2217 规范](https://www.rfc-editor.org/rfc/rfc2217)
- [pySerial 文档](https://pyserial.readthedocs.io/)
- [OpenOCD 文档](https://openocd.org/pages/documentation.html)

本工程使用了 ARM CMSIS-DAP / DAPLink 相关代码、Espressif ESP-IDF、TinyUSB 和 RFC2217 等组件；各第三方部分的使用与再分发应遵循其自身许可证。
