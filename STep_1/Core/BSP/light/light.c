//
// Created by keysk on 2025/11/20.
//

#include "light.h"

#define COMMAND_MODE  0x10
#define ADDRESS  0x46
#define SEND_LEN  1
#define RECEIVE_LEN  2

/*
 * 幂函数（底数都＞=0）
 * */
int power(uint8_t base, uint8_t index) {
  int result = 1;
  if (index == 0) {
    return 1;
  }
  for (uint8_t i = 0; i < index; i++) {
    result *= base;
  }
  return result;
}

// 传感器分辨率为1-65535
uint8_t Light_Read(uint16_t *lux) {
  if (lux == 0) {
    return 0U;
  }

  uint8_t command_data = COMMAND_MODE;
  uint8_t receive_light_data[2] = {0};

  if (I2C_WriteData(ADDRESS, &command_data, SEND_LEN) != 0U) {
    return 0U;
  }
  if (I2C_ReadDate(ADDRESS, receive_light_data, RECEIVE_LEN) != 0U) {
    return 0U;
  }

  uint16_t light_result = 0U;
  const uint16_t combined_data =
      (uint16_t)(((uint16_t)receive_light_data[0] << 8) | receive_light_data[1]);
  for (uint8_t i = 0U; i < 16U; i++) {
    if (((combined_data >> i) & 0x01U) != 0U) {
      light_result += (uint16_t)power(2U, i);
    }
  }

  *lux = (uint16_t)(light_result / 1.2);
  return 1U;
}

uint16_t Light_Get(void) {
  uint16_t lux = 0U;
  (void)Light_Read(&lux);
  return lux;
}
