#include "aht20.h"

#define AHT20_ADDRESS 0x70
#define AHT20_I2C_TIMEOUT_MS 100U

uint8_t readBuffer[6] = {0};

/**
 * @brief  初始化AHT20
 */
uint8_t AHT20_Init(void)
{
    uint8_t status = 1;
    uint8_t readBuffer = 0;
    uint8_t sendBuffer[3] = {0xBE, 0x08, 0x00};

  HAL_Delay(40);
  if (HAL_I2C_Master_Receive(&hi2c1, AHT20_ADDRESS,
                             &readBuffer, 1, AHT20_I2C_TIMEOUT_MS) != HAL_OK) {
    return 0;
                             }

  if ((readBuffer & 0x08U) == 0U &&
      HAL_I2C_Master_Transmit(&hi2c1, AHT20_ADDRESS,
                              sendBuffer, 3, AHT20_I2C_TIMEOUT_MS) != HAL_OK) {
    return 0;
                              }


  return status;
}


/**
 * @brief  获取温度和湿度
 * @param  Temperature: 存储获取到的温度
 * @param  Humidity: 存储获取到的湿度
 */
uint8_t AHT20_Read(float *Temperature, float *Humidity)
{
    uint8_t sendBuffer[3] = {0xAC, 0x33, 0x00};
    uint8_t readBuffer[6] = {0};

    if (HAL_I2C_Master_Transmit(&hi2c1, AHT20_ADDRESS,
                                sendBuffer, 3, AHT20_I2C_TIMEOUT_MS) != HAL_OK) {
        return 0;
                                }
    HAL_Delay(75);
    if (HAL_I2C_Master_Receive(&hi2c1, AHT20_ADDRESS,
                               readBuffer, 6, AHT20_I2C_TIMEOUT_MS) != HAL_OK ||
        (readBuffer[0] & 0x80U) != 0U) {
        return 0;
        }

    uint32_t data = ((uint32_t)readBuffer[3] >> 4)
                  + ((uint32_t)readBuffer[2] << 4)
                  + ((uint32_t)readBuffer[1] << 12);
    *Humidity = data * 100.0f / (1U << 20);

    data = (((uint32_t)readBuffer[3] & 0x0FU) << 16)
         + ((uint32_t)readBuffer[4] << 8)
         + (uint32_t)readBuffer[5];
    *Temperature = data * 200.0f / (1U << 20) - 50.0f;
    return 1;
}