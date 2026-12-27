# 应用入口与 DAP 互斥

`app.c` 默认初始化 USB CMSIS-DAP 和 CDC。开启 `CONFIG_DAP_ENABLE_WIFI` 后再启动 Wi-Fi、配网页面、无线 EDAP 和 RFC2217。
烧录和调试共用 CMSIS-DAP 命令通道，USB 与 TCP 是需要互斥的两个来源。

`main/main.c` 只负责启动：

```c
void app_main(void)
{
    ESP_ERROR_CHECK(app_init());
    app_run();
}
```

## 模块职责

| 文件 | 职责 |
| --- | --- |
| `app.c` / `app.h` | 统一初始化、USB 运行循环、DAP 会话互斥、UART 锁和 USB/无线串口转发 |
| `usb_app/usb_hid_app.c` | USB 请求收发、申请 USB 会话、断开及发送失败后的清理 |
| `remote_app/tcp_dap_server.c` | EDAP 帧解析、CRC、序号、心跳、申请与释放 TCP 会话 |
| `dap_app/dap_app.c` | 命令长度校验、DAP 执行任务、调用 CMSIS-DAP 核心 |
| `usb_app/usb_cdc_app.c` | CDC 接收回调、参数变化通知、未消费数据缓存 |
| `remote_app/rfc2217_app.c` | RFC2217 回调和网络发送队列，不直接读写 UART |
| `driver/cmsis_dap/`、`board/dap_board.c` | CMSIS-DAP 命令、SWD 时序和目标引脚 |

只有 `app.c` 调用内部 `dap_app_*` 接口。传输模块使用 `app.h`，避免绕过统一互斥。

## 初始化顺序

1. 初始化设备信息，创建 DAP 互斥锁，启动 DAP 执行器。
2. 初始化 USB HID/CDC 和 UART1，注册 CDC 收发、串口格式回调。
3. 初始化 USB PHY 和 TinyUSB，启动 HID 处理任务。
4. 仅无线版初始化网络栈和默认事件循环，初始化 Wi-Fi 驱动并启动管理任务。
5. 仅无线版启动配网页面、EDAP TCP 3240 服务和 RFC2217 TCP 2217 服务。
6. 启动 UART 接收任务和 CDC 处理任务；`app_run()` 持续处理 TinyUSB 事件。

`app_dap_is_ready()` 表示锁和 DAP 执行器已就绪，不代表 Wi-Fi 已取得 IP。
`app_init()` 成功后可重复调用；部分初始化失败时由 `main.c` 的
`ESP_ERROR_CHECK` 处理并重启，不支持部分初始化后的重复启动。

## Wi-Fi 常驻 AP+STA

`app.c` 调用 `wifi_manager_start()` 时，仅初始化存储和 Wi-Fi 驱动、注册事件并
创建管理任务。任务先设置 AP+STA 模式和热点参数，再调用 `esp_wifi_start()`；
收到 `WIFI_EVENT_AP_START` 后才尝试连接已保存的路由器，不再先启动纯 STA 模式。
热点名称默认为 `ESP32-DAP-Setup`，密码必须在 [menuconfig](../docs/GUIDE.md#8-wi-fi-配网与网络访问) 中设置，连接后访问
`http://192.168.4.1/` 配网；没有保存账号时也可直接使用热点。

AP 启动确认超时为 5 秒，一轮最多尝试 3 次、尝试间隔 1 秒；一轮失败后等待
30 秒再试。启动请求成功但未确认时，下一次尝试先停止 Wi-Fi，并等待上一轮
`AP_STOP` 回调完成，避免迟到事件污染下一轮。参数集中在 `config/wifi_config.h`。
API 返回成功不提前设置热点活动状态；`Persistent AP confirmed` 表示已收到
启动事件，仍需手机或电脑确认实际可发现性。首次 AP 启动失败不会退出管理任务，
也不主动重启整机；USB 和其他服务继续初始化。`app_init()` 成功不代表热点已就绪，
可通过管理状态中的 `softap_active` 查看启动事件确认结果。

STA 连接成功、断线或重连时，AP 均保持开启。已保存账号会持续自动重连，
重试等待从 3 秒逐步增加，最多 15 秒。新提交账号首次连接失败后最多再重试 5 次，
失败后等待重新配网，只有成功取得 IP 才保存新账号。重复请求配网不会重新配置活动 AP。

ESP32-S3 的 AP 和 STA 共用 2.4 GHz 无线信道；STA 接入路由器时 AP 会跟随其信道，
客户端在信道切换时可能短暂重连。USB 有线功能和网络服务仍由 `app.c` 统一初始化。

## 互斥的使用

传输模块按以下顺序访问目标：

```text
app_dap_acquire(owner)
    ↓ 成功后，该会话独占 DAP
app_dap_execute_owned(owner, request, ...)
    ↓ 可执行多条烧录或调试命令，空闲时仍保留所有权
app_dap_release(owner)
    ↓ 尝试 DAP_Disconnect，然后清除所有权
其他会话可以申请
```

`owner` 包含来源类型和非零会话 ID；同一个 USB 来源的旧、新会话也不能互相干扰。
申请失败返回 `ESP_ERR_INVALID_STATE`，EDAP 将它转换为 BUSY 应答。
USB HID 没有传输层 BUSY 状态，沿用 Invalid 应答，避免无响应。

互斥锁只保护所有权变更和一次同步 DAP 命令执行；网络收发、心跳等待和 USB
响应发送不持锁。会话所有权一直保留到释放，因此另一来源不能在两条命令之间插入操作。
各处理任务必须在正常结束、掉线、超时或发送失败时调用释放接口。

没有会话时，`app_dap_execute()` 仅允许 Info、HostStatus 和 Disconnect。
其他命令（包括组合命令）必须通过会话入口，防止绕过互斥。USB 插入或枚举不会自动独占 DAP。
USB 挂载、卸载和挂起回调只通知会话变化，由 HID 任务完成释放，不在 USB 回调中等待锁。

## USB 与无线串口

UART1 的 TX 为 GPIO17、RX 为 GPIO18，默认 115200、8N1。连接目标板时
GPIO17 接目标 RX、GPIO18 接目标 TX，并连接公共 GND，使用兼容的 3.3 V 电平。

USB CDC 到 UART 的接收回调、格式同步和 UART 初始化均由 `app.c` 组织。
电脑串口工具设置的波特率、5～8 数据位、无/奇/偶校验和 1/1.5/2 停止位
会应用到 UART。串口工具必须置 DTR；单纯插入 USB 线或执行 HID 烧录不占用 UART。

串口使用独立于 DAP 的互斥锁，规则如下：

- USB CDC 打开（DTR 为高且 USB 就绪）时，UART 收发优先走 USB。
- USB 打开期间，RFC2217 数据发送、波特率修改和清空请求返回失败，不改变 UART。
- USB 关闭或拔出后，仍连接的 RFC2217 客户端恢复使用 UART，并恢复其之前设置的波特率、8N1。
- 只有 `app.c` 的 `app_uart_rx` 任务读取 UART，不会由 USB 和网络任务分别抢读。
- UART 发往 USB 时保留未写完的部分；USB 发往 UART 时，回调返回实际消费长度，忙时重试。
- 网络发送通过 16 个 128 字节包的队列交给独立任务，慢网络不会阻塞 USB。
  队列满会记录丢包日志，不能保证无限流量下无损。
- 切换来源、重新打开串口或改变串口格式时会清除硬件接收缓存，避免旧数据混入新会话。
  软件暂存的 USB 数据按会话编号隔离。

`app_uart_usb` 任务处理 CDC 回调，UART 等待不阻塞 TinyUSB 主循环。
`app_uart_rx` 任务负责读取和分发，RFC2217 只通过 `app_uart_network_*` 访问硬件。

可先将 GPIO17 与 GPIO18 短接做回环测试：打开 USB CDC 串口，设 115200、8N1、
置 DTR，关闭本地回显，发送文本应收到相同文本。再接目标板验证双向收发。

## 验证与使用范围

构建固件：`idf.py build`。

本次串口修复使用临时主机替代接口测试，覆盖双向转发、完整串口格式、发送重试、
部分发送、重连清理、USB 优先和无线恢复，以及网络发送队列和旧会话数据丢弃。
主机测试不验证实际 USB、Wi-Fi、UART 电气时序或目标板，需要进行硬件回环和目标板实测。

无线 SWD 烧录和调试还需要电脑端支持自定义 EDAP 协议；此重构不包含电脑端适配器。
