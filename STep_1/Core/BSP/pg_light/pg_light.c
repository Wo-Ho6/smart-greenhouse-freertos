//
// Created by L on 2026/11/14.
//
#include "pg_light.h"
#include "main.h"

void Light_Init(void)
{
    Light_Off();
}

void Light_On(void)
{
    HAL_GPIO_WritePin(LIGHT_EN_GPIO_Port, LIGHT_EN_Pin, GPIO_PIN_SET);
}

void Light_Off(void)
{
    HAL_GPIO_WritePin(LIGHT_EN_GPIO_Port, LIGHT_EN_Pin, GPIO_PIN_RESET);
}