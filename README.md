# 基于 STM32 和 FreeRTOS 的智能温室

这是一个温室环境监测与控制学习项目：STM32 负责环境采集、本地交互和执行器控制；ESP32 作为 MQTT 网关，在手机与 STM32 之间转发命令和事件。

## 功能

- 读取 DHT11 温湿度、环境光照以及土壤和降雨相关模拟量。
- 使用 OLED 显示环境数据、阈值、控制模式和手动请求；通过按键和旋钮操作。
- 自动模式下，根据温度和光照控制风扇及补光灯；使用滞回区间减少阈值附近的频繁切换。
- 手动模式下，支持本地或远程请求控制风扇和补光灯。
- 水泵由独立逻辑根据土壤指标控制，具有运行超时、变化不足锁定及手动复位请求等保护逻辑。
- 使用 ESP32 连接 MQTT Broker，将手机命令经 UART 转发给 STM32，并将报警和命令处理结果发布到事件主题。

土壤和降雨数值是代码中基于 ADC 换算的相对指标，不代表已标定的精确含水率或降雨量。

## 系统架构

```text
手机 MQTT 客户端
        ↕ MQTT
    MQTT Broker
        ↕ Wi-Fi
     ESP32 网关
        ↕ UART3
 STM32F103 + FreeRTOS
    ├─ 传感器采集及水泵控制
    ├─ 风扇和补光灯控制
    ├─ 按键、旋钮输入
    └─ OLED 显示
```

### 硬件

项目采用两块 PCB：主板以 STM32 和信号引出接口为主；副板集中电源、MOS 管和电机驱动等功率部分。两块板均已打样。具体供电、电机驱动和接口接线请以对应原理图和硬件版本为准；上电前应核对供电电压、极性和接地。

外围包含 DHT11、光照传感器、土壤和降雨传感器、OLED、按键、旋钮、风扇、补光灯及水泵。

### 任务与通信

| 任务 | 职责 |
| --- | --- |
| SensorTask | 采集环境数据、更新状态、发送控制快照并处理水泵逻辑 |
| ControlTask | 根据当前模式、采集快照和手动请求控制风扇与补光灯 |
| InputTask | 轮询按键和旋钮，更新界面、阈值与控制请求 |
| ScreenTask | 读取状态快照并刷新 OLED |
| CommRxTask | 从队列取出串口字节、组帧、解析命令并生成 ACK |
| BLETask | 等待发送队列，通过 UART3 发送报警和 ACK |

`BLETask` 和 `BLEQueue` 沿用早期命名；当前通信链路使用 UART3 和 ESP32，而非蓝牙。串口接收使用逐字节中断与 FreeRTOS 队列，发送使用阻塞式 `HAL_UART_Transmit`。`FarmStateMutex` 用于保护主要共享状态，`i2c1Mutex` 用于保护 OLED 的 I2C1 访问。

## 控制逻辑

- **风扇自动控制**：温度达到最高温度阈值时开启；降至阈值减 1°C 时关闭。
- **补光灯自动控制**：光照不高于最低阈值时开启；达到最低阈值加 10 lx 时关闭。自动模式下光照读取无效时关闭灯。
- **手动控制**：风扇和补光灯按保存的手动请求控制。模式或请求变化后，由控制任务在后续处理快照时应用。
- **水泵**：不随风扇和灯的 AUTO/MANUAL 模式直接切换。启动时处于故障锁定；首页在锁定时长按 KEY3 约 3 秒可请求复位，由采集任务后续处理。
- **控制队列等待**：约 3 秒未收到控制消息或接收返回错误时，控制任务关闭风扇和灯。这不是对全部传感器有效性或数据新鲜度的完整检测。

## 本地操作

- KEY1：依次切换首页、阈值页和控制页。
- KEY2：切换风扇和补光灯的 AUTO / MANUAL 模式。
- 阈值页：旋钮在浏览模式选择阈值；KEY3 切换浏览/编辑；编辑模式下旋钮调整数值。
- 控制页：旋钮选择风扇或灯；在手动模式下按 KEY3 切换对应请求。
- 首页：水泵处于故障锁定时，长按 KEY3 约 3 秒请求复位。

OLED 上的 `FAN REQ` / `LIGHT REQ` 显示手动请求，不是自动模式输出或物理反馈。

## MQTT 命令

ESP32 订阅 `smartfarm/device01/command`，将接收到的单行命令通过 UART 转发给 STM32；报警和 ACK 发布到 `smartfarm/device01/event`。手机需要订阅事件主题才能看到回复。

进入手动模式：

```json
{"id":1,"target":"mode","value":"manual"}
```

打开补光灯：

```json
{"id":2,"target":"light","value":1}
```

关闭补光灯：

```json
{"id":3,"target":"light","value":0}
```

切回自动模式：

```json
{"id":4,"target":"mode","value":"auto"}
```

风扇使用 `target` 为 `"fan"`、`value` 为数字 `0` 或 `1`。当前解析器要求字段按 `id`、`target`、`value` 的顺序出现；自动模式下风扇和灯的手动命令返回 `manual_required`。

ACK 示例：

```json
{"type":"ack","id":2,"result":"accepted"}
```

`accepted` 表示 STM32 接受并更新了请求，不表示执行器的物理动作已得到反馈确认。事件可能因入队、串口或 MQTT 连接等原因丢失，当前没有完整的离线缓存与可靠重发机制。

## 串口连接

STM32 USART3 和 ESP32 Serial2 均为 `9600, 8N1`：

| STM32 | ESP32 |
| --- | --- |
| PB10 TX | GPIO16 RX |
| PB11 RX | GPIO17 TX |
| GND | GND |

调试时 ESP32 的 USB 串口监视器使用 115200 波特率。其他外设连接请根据实际硬件和工程配置核对。

## 构建和运行

### STM32

需要 CMake 3.22 或更高版本、Ninja 和 GNU Arm Embedded Toolchain。在 `STep_1/` 目录执行：

```bash
cmake --preset Debug
cmake --build --preset Debug
```

使用 ST-Link 或其他兼容工具将生成的固件烧录到 STM32。`STep_1/STep_1.ioc` 为 CubeMX 工程配置。

### ESP32

需要 PlatformIO。在 `Test_Smart/` 下，将 `include/config.example.h` 复制为 `include/config.h`，仅在本地填写 Wi-Fi 名称、密码和 MQTT Broker 地址。`config.h` 已加入 `.gitignore`，不要提交真实凭据。Broker 地址应为 ESP32 可以访问的地址；本地电脑运行 Broker 时，应填写电脑所在网络上的地址。

在 `Test_Smart/` 目录执行：

```bash
pio run -e esp32dev
pio run -e esp32dev -t upload
pio device monitor -b 115200
```

配置并启动 MQTT Broker，将手机和 ESP32 接入可访问 Broker 的网络；使用手机订阅事件主题，再向命令主题发送上述示例。

## 目录结构

```text
.
├── STep_1/      # STM32 固件、CubeMX 和 CMake 配置
├── Test_Smart/  # ESP32 PlatformIO 网关工程
└── README.md
```

## 已知问题与限制

- 曾观察到水泵接入负载并启动后 OLED 花屏或停止响应；断开水泵负载后，在原有软件控制条件下 OLED 正常。原因尚未确定，需要进一步排查。
- 串口接收故障后有清空队列、重新启动接收和重新同步帧边界的尝试，但尚未充分验证各种真实故障场景。
- ESP32 允许的命令正文长度与 STM32 行缓冲区上限存在一字节差异：128 字节正文会被 ESP32 转发，但 STM32 会丢弃该行。
- MQTT 断连时，当前实现不会对待发布事件做完整离线缓存；串口和 MQTT 消息也没有完整重发保证。
- `telemetry` 主题已定义，但当前代码没有周期性发布完整遥测数据。

## 第三方组件

项目使用 STM32 HAL、CMSIS、FreeRTOS 和 PubSubClient；第三方组件各自的许可证和版权声明适用于对应组件。
