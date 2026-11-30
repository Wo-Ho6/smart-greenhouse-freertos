#ifndef STEP_1_LIGHT_H
#define STEP_1_LIGHT_H
#include "light_i2c.h"

uint16_t Light_Get(void);
uint8_t Light_Read(uint16_t *lux);

#endif //STEP_1_LIGHT_H
