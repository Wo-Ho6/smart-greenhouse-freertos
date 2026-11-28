//
// Created by L on 2026/11/14.
//
#include "motor.h"
#include "main.h"

void Motor_Init(void)
{
    Motor_Stop();
}

void Motor_Forward(void)
{
    HAL_GPIO_WritePin(DRV8833_N1_GPIO_Port, DRV8833_N1_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(DRV8833_N2_GPIO_Port, DRV8833_N2_Pin, GPIO_PIN_RESET);
}

void Motor_Reverse(void)
{
    HAL_GPIO_WritePin(DRV8833_N1_GPIO_Port, DRV8833_N1_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(DRV8833_N2_GPIO_Port, DRV8833_N2_Pin, GPIO_PIN_SET);
}

void Motor_Stop(void)
{
    HAL_GPIO_WritePin(DRV8833_N1_GPIO_Port, DRV8833_N1_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(DRV8833_N2_GPIO_Port, DRV8833_N2_Pin, GPIO_PIN_RESET);
}