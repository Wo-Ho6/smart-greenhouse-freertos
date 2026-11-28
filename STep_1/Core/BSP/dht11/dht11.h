//
// Created by L on 2026/11/18.
//

#ifndef STEP_1_DHT11_H
#define STEP_1_DHT11_H

#include <stdint.h>

uint8_t DHT11_Init(void);
uint8_t DHT11_Read(float *temperature, float *humidity);

#endif //STEP_1_DHT11_H
