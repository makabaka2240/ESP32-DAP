# ESP32-S3 接线速查

![探针与目标板信号连接](../images/wiring.svg)

这是按固件信号绘制的接线图，不代表某款开发板的排针位置。接线前断电，按板上 **GPIO 编号** 核对原理图。默认固件按 16 MiB Flash、Octal PSRAM、240 MHz CPU 配置。具体开发板型号与 PCB 尚未确认。

| ESP32-S3 | 方向 | 目标板或接口 | 用途 |
| --- | --- | --- | --- |
| GPIO15 | 输出 | SWCLK | SWD 时钟 |
| GPIO16 | 双向 | SWDIO | SWD 数据 |
| GPIO6 | 开漏 | NRST | 建议连接，低有效，确认目标上拉 |
| GND | 共地 | GND | 必接 |
| GPIO17 | 输出 | UART RX | 可选，目标接收 |
| GPIO18 | 输入 | UART TX | 可选，目标发送 |
| GPIO19 / GPIO20 | USB | 原生 USB D− / D+ | 连接电脑，优先使用板载 USB OTG 插座 |

- 目标板独立供电，严禁并联两端供电输出。探针没有 VTref 自适应，信号应为 3.3 V 逻辑。其他电平需要转换，RS-232 / RS-485 需要对应收发器。
- 部分开发板有两个 USB 口。板载 USB 转 UART 可用于刷写探针及查看 UART0 日志。调试和 CDC 需接原生 USB。
- 初测 SWD 建议使用短线、1 MHz 起步。做串口回环时先断开目标，再将 GPIO17 与 GPIO18 短接，完成后拆除跳线。

配置来源包括 [SWD 引脚](../../board/dap_board.h)、[DAP 配置](../../config/DAP_config.h) 和 [UART 引脚](../../board/uart_board.h)。改动 SWD 引脚时请同步两处定义。
