//
// Created by L on 2026/11/14.
//

#ifndef STEP_1_CONTROLTASK_H
#define STEP_1_CONTROLTASK_H

#include "global/farmState.h"
#include <stdint.h>

typedef enum {
    CONTROL_MODE_MANUAL = 0,
    CONTROL_MODE_AUTO = 1
} ControlMode;

extern volatile ControlMode g_controlMode;
extern volatile uint8_t g_manualFanOn;
extern volatile uint8_t g_manualLightOn;
void ControlTask_ApplyManualControl(void);

typedef struct {
    FarmState state;
    ControlMode mode;
    FarmSafeRange safeRange;
} ControlMessage;

void StartControlTask(void *argument);

#endif //STEP_1_CONTROLTASK_H
