//
// Created by L on 2026/11/14.
//

#include "ControlTask.h"
#include "cmsis_os2.h"
#include "pg_light/pg_light.h"
#include "main.h"
#include "motor/motor.h"

volatile ControlMode g_controlMode = CONTROL_MODE_AUTO;

static uint8_t fanRunning;
static uint8_t lightRunning;

static void ControlAutomatic(const FarmState *state,const FarmSafeRange *safeRange)
{
    if (!fanRunning && state->temperature >= safeRange->maxTemperature) {
        Motor_Forward();
        fanRunning = 1U;
    } else if (fanRunning &&
               state->temperature <= safeRange->maxTemperature - 1.0f) {
        Motor_Stop();
        fanRunning = 0U;
               }

    if (!state->lightSensorValid) {
        Light_Off();
        lightRunning = 0U;
    } else if (!lightRunning &&
               state->lightIntensity <= safeRange->minLightIntensity) {
        Light_On();
        lightRunning = 1U;
               } else if (lightRunning &&
                          state->lightIntensity >= safeRange->minLightIntensity + 10U) {
                   Light_Off();
                   lightRunning = 0U;
                          }
}

void StartControlTask(void *argument)
{
    ControlMessage message;
    (void)argument;

    Motor_Stop();
    Light_Off();

    for (;;) {
        if (osMessageQueueGet(ControlQueueHandle,
                              &message,
                              NULL,
                              3000U) == osOK) {
            osMutexAcquire(FarmStateMutexHandle, osWaitForever);

            if (g_controlMode == CONTROL_MODE_AUTO) {
                ControlAutomatic(&message.state, &message.safeRange);
            } else {
                ControlTask_ApplyManualControl();
                fanRunning = g_manualFanOn;
                lightRunning = g_manualLightOn;
            }

            osMutexRelease(FarmStateMutexHandle);
                              }
        else {
            Motor_Stop();
            Light_Off();
            fanRunning = 0U;
            lightRunning = 0U;
        }
    }
}

volatile uint8_t g_manualFanOn = 0U;
volatile uint8_t g_manualLightOn = 0U;

void ControlTask_ApplyManualControl(void)
{
    if (g_manualFanOn) {
        Motor_Forward();
    } else {
        Motor_Stop();
    }

    if (g_manualLightOn) {
        Light_On();
    } else {
        Light_Off();
    }
}