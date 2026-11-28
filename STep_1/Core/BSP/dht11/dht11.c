//
// Created by L on 2026/11/18.
//
#include "dht11.h"
#include "main.h"
#include "tim.h"
#include "cmsis_os2.h"
#include "FreeRTOS.h"
#include "task.h"

#define DHT11_PORT GPIOB
#define DHT11_PIN  GPIO_PIN_13

static void DHT11_SetInput(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = DHT11_PIN;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(DHT11_PORT, &gpio);
}

static void DHT11_SetOutput(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = DHT11_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(DHT11_PORT, &gpio);
}

/* TIM2 必须配置为 1 MHz、周期 65535。 */
static uint16_t DHT11_Elapsed(uint16_t start)
{
    return (uint16_t)((uint16_t)__HAL_TIM_GET_COUNTER(&htim2) - start);
}

static void DHT11_DelayUs(uint16_t us)
{
    uint16_t start = (uint16_t)__HAL_TIM_GET_COUNTER(&htim2);
    while (DHT11_Elapsed(start) < us) {
    }
}

/* 等待引脚离开指定电平；超时返回 0。 */
static uint8_t DHT11_WaitWhile(GPIO_PinState level, uint16_t timeoutUs)
{
    uint16_t start = (uint16_t)__HAL_TIM_GET_COUNTER(&htim2);
    while (HAL_GPIO_ReadPin(DHT11_PORT, DHT11_PIN) == level) {
        if (DHT11_Elapsed(start) >= timeoutUs) {
            return 0U;
        }
    }
    return 1U;
}

uint8_t DHT11_Init(void)
{
    DHT11_SetInput();
    return HAL_TIM_Base_Start(&htim2) == HAL_OK ? 1U : 0U;
}

uint8_t DHT11_Read(float *temperature, float *humidity)
{
    uint8_t data[5] = {0};
    uint8_t ok = 0U;

    if (temperature == NULL || humidity == NULL) {
        return 0U;
    }

    /* 主机拉低至少 18 ms，向传感器发起测量。 */
    HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_SET);
    DHT11_SetOutput();
    HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_RESET);

    if (osDelay(20U) != osOK) {
        DHT11_SetInput();
        return 0U;
    }

    /* 接收数据时短暂防止任务切换，以减少时序干扰。 */
    taskENTER_CRITICAL();
    HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_SET);
    DHT11_SetInput();

    if (!DHT11_WaitWhile(GPIO_PIN_SET, 120U) ||
        !DHT11_WaitWhile(GPIO_PIN_RESET, 120U) ||
        !DHT11_WaitWhile(GPIO_PIN_SET, 120U)) {
        goto done;
    }

    for (uint8_t byte = 0; byte < 5U; byte++) {
        for (uint8_t bit = 0; bit < 8U; bit++) {
            if (!DHT11_WaitWhile(GPIO_PIN_RESET, 100U)) {
                goto done;
            }

            DHT11_DelayUs(40U);
            data[byte] <<= 1;

            if (HAL_GPIO_ReadPin(DHT11_PORT, DHT11_PIN) == GPIO_PIN_SET) {
                data[byte] |= 1U;
                if (!DHT11_WaitWhile(GPIO_PIN_SET, 120U)) {
                    goto done;
                }
            }
        }
    }

    ok = 1U;

done:
    taskEXIT_CRITICAL();

    if (!ok ||
        data[4] != (uint8_t)(data[0] + data[1] + data[2] + data[3])) {
        return 0U;
    }

    *humidity = (float)data[0];
    *temperature = (float)data[2];
    return 1U;
}