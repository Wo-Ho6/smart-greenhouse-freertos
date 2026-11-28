/**
 * @file BleTask.c
 * @brief UART3 通信任务（文件和发送队列沿用早期 BLE 命名）
 * 
 * 本任务负责：
 * 1. 从BLE队列接收报警消息
 * 2. 通过 UART3 将消息发送到 ESP32
 * 3. 发送后释放消息内存，并通过中断和队列接收命令
 * 
 * 发送和接收任务优先级：osPriorityNormal
 * 发送任务在启动测试延时后阻塞等待队列消息
 * 
 * 消息格式：
 * JSON格式的字符串，例如：{"type":"warning", "reason":"temperature_high", "value":35.5}
 * 
 * @note 
 * - 消息由SensorTask通过pvPortMalloc分配内存创建
 * - 本任务负责在发送完成后使用vPortFree释放内存
 * - 发送使用阻塞式 HAL_UART_Transmit，接收使用 UART 中断
 */

#include "cmsis_os2.h"
#include "main.h"
#include "stm32f1xx_hal_uart.h"
#include "usart.h"
#include <stdio.h>
#include <string.h>
#include "freertos.h"
#include "ControlTask.h"
#include <ctype.h>
#include <stdlib.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
/**
 * @brief 蓝牙通信任务主函数
 * 
 * 任务执行流程：
 * 1. 从BLE队列阻塞等待消息（队列为空时任务挂起）
 * 2. 收到消息后，通过 UART3 阻塞发送到 ESP32
 * 3. 发送成功时追加换行符
 * 4. 释放消息内存（使用vPortFree）
 * 5. 继续等待下一条消息
 * 
 * @param argument 任务参数（未使用）
 * 
 * @note 
 * - 使用osWaitForever阻塞等待，队列为空时任务挂起，不占用CPU
 * - 消息指针存储在队列中，实际消息内容在FreeRTOS堆中
 * - 正文或换行发送失败时记录错误计数
 */
// 可以在调试器中查看这两个计数，判断串口发送是否失败
volatile uint32_t uart3TxErrorCount = 0;
volatile uint32_t bleQueueErrorCount = 0;
volatile uint32_t uart3TxStage = 0;      // 1：发送内容，2：发送换行
volatile uint32_t uart3TxElapsed = 0;    // 最近一次发送消耗的 HAL tick

#define COMMAND_LINE_SIZE 128

volatile uint32_t uart3RxErrorCount = 0;
// 中断收到的字节先放进队列，由接收任务取出
static QueueHandle_t uart3RxQueue = NULL;
static uint8_t uart3RxByte;

// 用于调试观察
volatile uint32_t uart3RxByteCount = 0;
volatile uint32_t uart3RxQueueFullCount = 0;
volatile uint32_t uart3RxUartErrorCount = 0;
volatile uint32_t uart3RxLastHalError = 0;
volatile uint32_t uart3RxStartErrorCount = 0;
volatile uint32_t uart3RxLineOverflowCount = 0;
volatile uint32_t uart3RxLineCount = 0;
volatile uint8_t uart3RxFault = 0;
volatile uint32_t uart3RxRecoveryCount = 0;
volatile uint32_t uart3RxRecoveryFailCount = 0;

volatile char uart3RxLastLine[COMMAND_LINE_SIZE] = {0};

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART3) {
        return;
    }
    // HAL 正在处理带错误的接收时，不重新启动接收，
    // 也不把这个可疑字节放进队列。
    if (huart->ErrorCode != HAL_UART_ERROR_NONE) {
        return;
    }

    // 已经出现队列满等故障时，等待后续恢复处理。
    if (uart3RxFault) {
        return;
    }
    uint8_t receivedByte = uart3RxByte;
    BaseType_t higherPriorityTaskWoken = pdFALSE;

    uart3RxByteCount++;

    // 先准备接收下一个字节
    if (HAL_UART_Receive_IT(&huart3, &uart3RxByte, 1U) != HAL_OK) {
        uart3RxStartErrorCount++;
        uart3RxFault = 1U;
    }

    // 接收故障由任务处理；故障期间不再入队。
    if (!uart3RxFault && uart3RxQueue != NULL) {
        if (xQueueSendFromISR(
                uart3RxQueue,
                &receivedByte,
                &higherPriorityTaskWoken
            ) != pdPASS) {
            uart3RxQueueFullCount++;
            uart3RxFault = 1U;
            }
    }

    portYIELD_FROM_ISR(higherPriorityTaskWoken);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART3) {
        uart3RxLastHalError = huart->ErrorCode;
        uart3RxUartErrorCount++;
        uart3RxFault = 1U;
    }
}



// 可以在 CLion Watches 里观察 ACK 是否入队失败
volatile uint32_t ackQueueErrorCount = 0;

static void QueueCommandAck(unsigned long id, const char *result)
{
    char *reply = pvPortMalloc(96);

    if (reply == NULL) {
        ackQueueErrorCount++;
        return;
    }

    int length = snprintf(
        reply,
        96,
        "{\"type\":\"ack\",\"id\":%lu,\"result\":\"%s\"}",
        id,
        result
    );

    if (length <= 0 || length >= 96) {
        ackQueueErrorCount++;
        vPortFree(reply);
        return;
    }

    if (osMessageQueuePut(BLEQueueHandle, &reply, 0U, 0U) != osOK) {
        ackQueueErrorCount++;
        vPortFree(reply);
    }
}

volatile uint32_t cmdAcceptedCount = 0;
volatile uint32_t cmdRejectedCount = 0;

// 跳过字段之间允许出现的空格和制表符
static void skipSpaces(const char **p)
{
    while (**p == ' ' || **p == '\t') {
        (*p)++;
    }
}

// 从当前位置检查并消耗一个固定内容
static int takeToken(const char **p, const char *token)
{
    skipSpaces(p);

    size_t n = strlen(token);
    if (strncmp(*p, token, n) != 0) {
        return 0;
    }

    *p += n;
    return 1;
}

typedef enum {
    COMMAND_MODE,
    COMMAND_FAN,
    COMMAND_LIGHT
} CommandTarget;

typedef struct {
    uint32_t id;
    CommandTarget target;
    uint8_t value;
} RemoteCommand;

// 只接受约定字段顺序：id、target、value
static int parseCommand(const char *line, RemoteCommand *cmd)
{
    const char *p = line;
    uint32_t id = 0U;

    if (!takeToken(&p, "{") ||
        !takeToken(&p, "\"id\"") ||
        !takeToken(&p, ":")) {
        return 0;
    }

    skipSpaces(&p);

    if (*p < '0' || *p > '9') {
        return 0;
    }

    if (*p == '0' && p[1] >= '0' && p[1] <= '9') {
        return 0;
    }

    while (*p >= '0' && *p <= '9') {
        uint32_t digit = (uint32_t)(*p - '0');

        if (id > (UINT32_MAX - digit) / 10U) {
            return 0;
        }

        id = id * 10U + digit;
        p++;
    }

    if (!takeToken(&p, ",") ||
        !takeToken(&p, "\"target\"") ||
        !takeToken(&p, ":")) {
        return 0;
    }

    skipSpaces(&p);

    if (strncmp(p, "\"mode\"", 6U) == 0) {
        cmd->target = COMMAND_MODE;
        p += 6U;
    } else if (strncmp(p, "\"fan\"", 5U) == 0) {
        cmd->target = COMMAND_FAN;
        p += 5U;
    } else if (strncmp(p, "\"light\"", 7U) == 0) {
        cmd->target = COMMAND_LIGHT;
        p += 7U;
    } else {
        return 0;
    }

    if (!takeToken(&p, ",") ||
        !takeToken(&p, "\"value\"") ||
        !takeToken(&p, ":")) {
        return 0;
    }

    skipSpaces(&p);

    if (cmd->target == COMMAND_MODE) {
        if (strncmp(p, "\"manual\"", 8U) == 0) {
            cmd->value = 1U;
            p += 8U;
        } else if (strncmp(p, "\"auto\"", 6U) == 0) {
            cmd->value = 0U;
            p += 6U;
        } else {
            return 0;
        }
    } else {
        // 风扇和灯只接受数字 0 或 1，不加引号
        if (*p != '0' && *p != '1') {
            return 0;
        }

        cmd->value = (uint8_t)(*p - '0');
        p++;
    }

    if (!takeToken(&p, "}")) {
        return 0;
    }

    skipSpaces(&p);

    if (*p != '\0') {
        return 0;
    }

    cmd->id = id;
    return 1;
}

static void ProcessCommandLine(const char *line)
{
    RemoteCommand cmd;
    const char *result = "accepted";

    if (line == NULL || !parseCommand(line, &cmd)) {
        cmdRejectedCount++;
        QueueCommandAck(0UL, "invalid_command");
        return;
    }

    if (osMutexAcquire(FarmStateMutexHandle, osWaitForever) != osOK) {
        cmdRejectedCount++;
        QueueCommandAck((unsigned long)cmd.id, "mutex_error");
        return;
    }

    if (cmd.target == COMMAND_MODE) {
        g_controlMode = cmd.value
            ? CONTROL_MODE_MANUAL
            : CONTROL_MODE_AUTO;
    } else if (g_controlMode != CONTROL_MODE_MANUAL) {
        result = "manual_required";
    } else if (cmd.target == COMMAND_FAN) {
        g_manualFanOn = cmd.value;
    } else if (cmd.target == COMMAND_LIGHT) {
        g_manualLightOn = cmd.value;
    }

    osMutexRelease(FarmStateMutexHandle);

    if (strcmp(result, "accepted") == 0) {
        cmdAcceptedCount++;
    } else {
        cmdRejectedCount++;
    }

    QueueCommandAck((unsigned long)cmd.id, result);
}

static int RecoverUart3Rx(void)
{
    HAL_StatusTypeDef status;
    BaseType_t queueStatus;

    // USART3 中断优先级在当前工程中为 5，
    // 这里用 FreeRTOS 临界区防止恢复过程与中断回调同时操作接收状态。
    taskENTER_CRITICAL();

    // 只停止接收，不停止现有的串口发送。
    status = HAL_UART_AbortReceive(&huart3);

    if (status != HAL_OK) {
        uart3RxRecoveryFailCount++;
        taskEXIT_CRITICAL();
        return 0;
    }

    // 丢弃故障前尚未处理的字节
    queueStatus = xQueueReset(uart3RxQueue);

    if (queueStatus != pdPASS) {
        uart3RxRecoveryFailCount++;
        taskEXIT_CRITICAL();
        return 0;
    }

    // 清除可能残留的接收错误状态
    __HAL_UART_CLEAR_OREFLAG(&huart3);

    uart3RxFault = 0U;

    status = HAL_UART_Receive_IT(&huart3, &uart3RxByte, 1U);

    if (status != HAL_OK) {
        uart3RxFault = 1U;
        uart3RxRecoveryFailCount++;
        taskEXIT_CRITICAL();
        return 0;
    }

    uart3RxRecoveryCount++;

    taskEXIT_CRITICAL();
    return 1;
}

void StartCommRxTask(void *argument)
{
    (void)argument;

    char line[COMMAND_LINE_SIZE];
    size_t length = 0U;
    uint8_t overflow = 0U;
    uint8_t ch;
    uint8_t discardUntilNewline = 0U;

    // 给最多 160 个接收到的字节提供缓冲空间
    uart3RxQueue = xQueueCreate(160U, sizeof(uint8_t));

    if (uart3RxQueue == NULL) {
        uart3RxStartErrorCount++;
        uart3RxFault = 1U;
        osThreadExit();
        return;
    }

    // 开始通过中断接收第一个字节
    if (HAL_UART_Receive_IT(&huart3, &uart3RxByte, 1U) != HAL_OK) {
        uart3RxStartErrorCount++;
        uart3RxFault = 1U;
        osThreadExit();
        return;
    }

    for (;;) {
        if (uart3RxFault) {
            // 丢弃任务里尚未拼完的那一行
            length = 0U;
            overflow = 0U;

            // 恢复后丢弃数据，直到遇到下一条换行符
            discardUntilNewline = 1U;

            if (!RecoverUart3Rx()) {
                osDelay(100U);
            }

            continue;
        }

        // 定时醒来检查故障；等待期间任务仍然是阻塞状态
        if (xQueueReceive(
                uart3RxQueue,
                &ch,
                pdMS_TO_TICKS(50U)
            ) != pdPASS) {
            continue;
            }

        // 等待期间可能发生了串口错误
        if (uart3RxFault) {
            continue;
        }

        if (discardUntilNewline) {
            if (ch == '\n') {
                discardUntilNewline = 0U;
            }
            continue;
        }

        if (ch == '\r') {
            continue;
        }

        if (ch == '\n') {
            if (!overflow && length > 0U && !uart3RxFault) {
                line[length] = '\0';

                // 保存最后一行，方便在调试器里查看。
                for (size_t i = 0U; i <= length; i++) {
                    uart3RxLastLine[i] = line[i];
                }

                uart3RxLineCount++;
                ProcessCommandLine(line);
            }

            length = 0U;
            overflow = 0U;
            continue;
        }

        if (!overflow) {
            if (length < sizeof(line) - 1U) {
                line[length++] = (char)ch;
            } else {
                overflow = 1U;
                uart3RxLineOverflowCount++;
            }
        }
    }
}
void StartBLETask(void *argument)
{
    (void)argument;
    // 临时测试：等待 ESP32 启动并连接 MQTT
    osDelay(10000);

    // 末尾的 \n 表示一条消息结束
    uint8_t testMessage[] = "{\"type\":\"test\",\"source\":\"stm32\"}\n";

    if (HAL_UART_Transmit(
            &huart3,
            testMessage,
            sizeof(testMessage) - 1,
            250
        ) != HAL_OK) {
        uart3TxErrorCount++;
        }
    for (;;) {
        char *msg = NULL;

        // 等待 SensorTask 放入报警消息
        osStatus_t queueStatus = osMessageQueueGet(
            BLEQueueHandle,
            &msg,
            NULL,
            osWaitForever
        );

        if (queueStatus != osOK) {
            bleQueueErrorCount++;
            osDelay(10);
            continue;
        }

        if (msg == NULL) {
            bleQueueErrorCount++;
            continue;
        }

        // 第一步：发送 JSON 内容
        uart3TxStage = 1;
        uint32_t startTick = HAL_GetTick();

        HAL_StatusTypeDef txStatus = HAL_UART_Transmit(
            &huart3,
            (uint8_t *)msg,
            (uint16_t)strlen(msg),
            250
        );

        uart3TxElapsed = HAL_GetTick() - startTick;

        if (txStatus == HAL_OK) {
            // 第二步：发送换行符
            uint8_t newline = '\n';

            uart3TxStage = 2;
            startTick = HAL_GetTick();

            txStatus = HAL_UART_Transmit(
                &huart3,
                &newline,
                1,
                250
            );

            uart3TxElapsed = HAL_GetTick() - startTick;
        }

        if (txStatus != HAL_OK) {
            uart3TxErrorCount++;
        }

        // 消息由 SensorTask 分配，这里发送结束后释放
        vPortFree(msg);
    }
}