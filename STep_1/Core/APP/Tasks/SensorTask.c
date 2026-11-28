/**
 * @file SensorTask.c
 * @brief 传感器数据采集和报警检测任务
 * 
 * 本任务负责：
 * 1. 初始化和读取 DHT11、土壤、光照和降雨相关输入
 * 2. 定期读取传感器数据并更新全局状态
 * 3. 检查环境参数是否超出安全范围
 * 4. 当检测到异常时，发送报警消息到BLE队列并启动蜂鸣器
 * 
 * 任务优先级：osPriorityNormal
 * 正常循环结束时延时 1000 tick，实际周期还包括采集和调度时间
 */

#include "dht11/dht11.h"
#include "cmsis_os2.h"
#include "freertos.h"
#include "global/farmState.h"
#include "light/light.h"
#include "main.h"
#include "rain/rain.h"
#include "soil_moisture/soil_moisture.h"
#include "pump/pump.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "utils.h"
#include "BeepTimer.h"
#include "ControlTask.h"
#include "motor/motor.h"
#include "pg_light/pg_light.h"

/**
 * @brief 发送浮点数类型的报警消息
 * 
 * 分配内存创建JSON格式的报警消息，并通过队列发送给BLETask
 * 消息格式：{"type":"warning", "reason":"报警原因", "value":数值}
 * 
 * @param reason 报警原因字符串（如"temperature_high"）
 * @param value 报警时的数值（浮点数）
 * 
 * @note 使用pvPortMalloc分配内存，BLETask负责释放
 */
static void SendWarningFloat(const char *reason, float value) {
  // 在FreeRTOS堆中分配内存用于存储消息
  char *msg = pvPortMalloc(100);
  if (msg == NULL) {
    return; // 内存分配失败，直接返回
  }
  
  // 将浮点数转换为整数和小数部分
  int minInt, minDec;
  floatToIntDec(value, &minInt, &minDec);
  
  // 格式化JSON消息
  snprintf(msg, 100, "{\"type\":\"warning\", \"reason\":\"%s\", \"value\":%d.%d}", reason, minInt, minDec);
  
  // 将消息指针放入BLE队列，等待BLETask处理
  if (osMessageQueuePut(BLEQueueHandle, &msg, 0, 0) != osOK) {
    vPortFree(msg);
  }
}

/**
 * @brief 发送整数类型的报警消息
 * 
 * 分配内存创建JSON格式的报警消息，并通过队列发送给BLETask
 * 消息格式：{"type":"warning", "reason":"报警原因", "value":数值}
 * 
 * @param reason 报警原因字符串（如"soil_moisture_low"）
 * @param value 报警时的数值（整数）
 * 
 * @note 使用pvPortMalloc分配内存，BLETask负责释放
 */
static void SendWarningInt(const char *reason, int value) {
  // 在FreeRTOS堆中分配内存用于存储消息
  char *msg = pvPortMalloc(100);
  if (msg == NULL) {
    return; // 内存分配失败，直接返回
  }
  
  // 格式化JSON消息
  snprintf(msg, 100, "{\"type\":\"warning\", \"reason\":\"%s\", \"value\":%d}", reason, value);
  
  // 将消息指针放入BLE队列，等待BLETask处理
  if (osMessageQueuePut(BLEQueueHandle, &msg, 0, 0) != osOK) {
    vPortFree(msg);
  }
}

/**
 * @brief 检查浮点数是否在安全范围内
 * 
 * 如果值超出范围，发送相应的报警消息
 * 
 * @param value 要检查的浮点数值
 * @param min 最小值阈值
 * @param max 最大值阈值
 * @param minReason 低于最小值时的报警原因字符串
 * @param maxReason 高于最大值时的报警原因字符串
 * @return 返回1表示有报警，返回0表示正常
 */
static uint8_t CheckRangeFloat(float value, float min, float max, const char *minReason, const char *maxReason) {
  uint8_t warning = 0;
  
  // 检查是否低于最小值
  if (value < min) {
    SendWarningFloat(minReason, value);
    warning = 1;
  }
  
  // 检查是否高于最大值
  if (value > max) {
    SendWarningFloat(maxReason, value);
    warning = 1;
  }
  
  return warning;
}

/**
 * @brief 检查整数是否在安全范围内
 * 
 * 如果值超出范围，发送相应的报警消息
 * 
 * @param value 要检查的整数值
 * @param min 最小值阈值
 * @param max 最大值阈值
 * @param minReason 低于最小值时的报警原因字符串
 * @param maxReason 高于最大值时的报警原因字符串
 * @return 返回1表示有报警，返回0表示正常
 */
static uint8_t CheckRangeInt(int value, int min, int max, const char *minReason, const char *maxReason) {
  uint8_t warning = 0;
  
  // 检查是否低于最小值
  if (value < min) {
    SendWarningInt(minReason, value);
    warning = 1;
  }
  
  // 检查是否高于最大值
  if (value > max) {
    SendWarningInt(maxReason, value);
    warning = 1;
  }
  
  return warning;
}

/**
 * @brief 传感器任务主函数
 * 
 * 任务执行流程：
 * 1. 初始化环境安全范围阈值
 * 2. 初始化 DHT11，并在循环中初始化及读取 ADC
 * 3. 进入主循环：
 *    - 读取所有传感器数据
 *    - 更新全局状态变量
 *    - 检查各参数是否超出安全范围
 *    - 如有异常，发送报警并启动蜂鸣器
 *    - 延时1秒后继续下一次循环
 * 
 * @param argument 任务参数（未使用）
 * 
 * @note 
 * - OLED 使用硬件 I2C1；光照传感器使用独立的软件 I2C
 * - 正常循环末尾延时 1000 tick，实际周期还包括采集和调度时间
 */
void StartSensorTask(void *argument) {
  // 初始化环境安全范围阈值（设置默认值）
  EnvSafeRange_Init();
  
  // 初始化 DHT11 温湿度传感器
  uint8_t dht11Ready = DHT11_Init();
  osDelay(1000U);  // 给 DHT11 上电稳定时间
  
  // 初始化其他传感器（使用ADC，不需要I2C）
  uint8_t adcReady = 0U;
  //Rain_init();           // 降雨量传感器
 // SoilMoisture_init();   // 土壤湿度传感器

  static uint8_t pumpRunning = 0U;
  static uint8_t pumpFault = 1U;
  static uint16_t pumpStartMoisture = 0U;
  static uint32_t pumpStartTick = 0U;


  // 主循环：定期采集传感器数据并检测报警
  for (;;) {

    if (!dht11Ready) {
      dht11Ready = DHT11_Init();

      if (!dht11Ready) {
        if (pumpRunning) {
          pumpFault = 1U;
        }
        Pump_Off();
        pumpRunning = 0U;
        osMutexAcquire(FarmStateMutexHandle, osWaitForever);
        farmState.waterPumpState = 0U;
        farmState.pumpFault = pumpFault;
        pumpResetRequested = 0U;
        osMutexRelease(FarmStateMutexHandle);
        Beep_on();
        osDelay(1000);
        continue;
      }
    }

    if (!adcReady) {
      adcReady = (uint8_t)(Rain_init() && SoilMoisture_init());
      if (!adcReady) {
        if (pumpRunning) {
          pumpFault = 1U;
        }
        Pump_Off();
        pumpRunning = 0U;
        osMutexAcquire(FarmStateMutexHandle, osWaitForever);
        farmState.waterPumpState = 0U;
        farmState.pumpFault = pumpFault;
        pumpResetRequested = 0U;
        osMutexRelease(FarmStateMutexHandle);
        Beep_on();
        osDelay(1000);
        continue;
      }
    }

    float temperature = 0.0f;
    float humidity = 0.0f;
    uint16_t rainGauge = 0U;
    uint16_t soilMoisture = 0U;
    uint16_t lightIntensity = 0U;
    uint8_t lightSensorValid = 0U;
    // 读取AHT20温湿度传感器数据（需要I2C通信，使用互斥锁保护）
    if (!DHT11_Read(&temperature, &humidity)) {
      if (pumpRunning) {
        pumpFault = 1U;
      }
      Pump_Off();
      pumpRunning = 0U;
      osMutexAcquire(FarmStateMutexHandle, osWaitForever);
      farmState.waterPumpState = 0U;
      farmState.pumpFault = pumpFault;
      pumpResetRequested = 0U;
      osMutexRelease(FarmStateMutexHandle);
      Beep_on();
      osDelay(1000);
      continue;
    }

    // 读取其他传感器数据（使用ADC，不需要互斥锁）
    rainGauge = Rain_Get();           // 读取降雨量
    soilMoisture = SoilMoisture_Get(); // 读取土壤湿度
    lightSensorValid = Light_Read(&lightIntensity);    // 读取光照强度

    FarmSafeRange safeRange;
    ControlMode mode;

    osMutexAcquire(FarmStateMutexHandle, osWaitForever);
    safeRange = farmSafeRange;
    mode = g_controlMode;
    if (pumpResetRequested) {
      pumpResetRequested = 0U;
      pumpFault = 0U;
      farmState.pumpFault = 0U;
    }
    osMutexRelease(FarmStateMutexHandle);


    // 根据土壤湿度自动控制水泵
    // 当土壤湿度低于最低阈值时打开水泵，高于最低阈值时关闭水泵

    const uint16_t pumpStopMoisture =
    safeRange.minSoilMoisture > 90U
        ? 100U
        : safeRange.minSoilMoisture + 10U;

    if (pumpRunning) {
      uint32_t elapsedTicks = osKernelGetTickCount() - pumpStartTick;
      uint32_t tickFreq = osKernelGetTickFreq();

      if (elapsedTicks >= 120U * tickFreq) {
        Pump_Off();
        pumpRunning = 0U;
        pumpFault = 1U;
      } else if (soilMoisture >= pumpStopMoisture) {
        Pump_Off();
        pumpRunning = 0U;
      } else if (elapsedTicks >= 60U * tickFreq &&
                 soilMoisture < pumpStartMoisture + 3U) {
        Pump_Off();
        pumpRunning = 0U;
        pumpFault = 1U;
                 }
    } else if (!pumpFault && soilMoisture < safeRange.minSoilMoisture) {
      pumpStartMoisture = soilMoisture;
      pumpStartTick = osKernelGetTickCount();
      Pump_On();
      pumpRunning = 1U;
    }

    FarmState sample = {
      .temperature = temperature,
      .humidity = humidity,
      .rainGauge = rainGauge,
      .soilMoisture = soilMoisture,
      .lightIntensity = lightIntensity,
      .lightSensorValid = lightSensorValid,
      .waterPumpState = pumpRunning,
      .pumpFault = pumpFault
    };

    osMutexAcquire(FarmStateMutexHandle, osWaitForever);
    farmState = sample;
    osMutexRelease(FarmStateMutexHandle);

    ControlMessage controlMessage = {
      .state = sample,
      .safeRange = safeRange,
      .mode = mode
    };

    ControlMessage pendingMessage;

    while (osMessageQueueGet(ControlQueueHandle,
                             &pendingMessage,
                             NULL,
                             0U) == osOK) {
      /* 丢弃尚未处理的旧状态快照 */
                             }

    if (osMessageQueuePut(ControlQueueHandle,
                          &controlMessage,
                          0U,
                          0U) != osOK) {
      Pump_Off();
      Motor_Stop();
      Light_Off();
      Error_Handler();
                          }

    // 检查各环境参数是否超出安全范围，累计报警标志
    uint8_t warning = pumpFault;
    warning += CheckRangeFloat(temperature, safeRange.minTemperature,
                               safeRange.maxTemperature, "temperature_low", "temperature_high");
    warning += CheckRangeFloat(humidity, safeRange.minHumidity,
                               safeRange.maxHumidity, "humidity_low", "humidity_high");
    
    // 降雨量只有上限检查（超过阈值才报警）
    if (rainGauge > safeRange.maxRainGauge) {
      warning += 1;
      SendWarningInt("rain_gauge_high", safeRange.maxRainGauge);
    }
    
    warning += CheckRangeInt(soilMoisture, safeRange.minSoilMoisture,
                             safeRange.maxSoilMoisture, "soil_moisture_low", "soil_moisture_high");
    if (lightSensorValid) {
      warning += CheckRangeInt(lightIntensity, safeRange.minLightIntensity,
                               safeRange.maxLightIntensity,
                               "light_intensity_low", "light_intensity_high");
    } else {
      warning++;
      SendWarningInt("light_sensor_error", 0);
    }
   
    // 根据报警标志控制蜂鸣器
    if (warning > 0) {
      Beep_on();  // 有报警，启动蜂鸣器
    } else {
      Beep_off(); // 无报警，关闭蜂鸣器
    }
    
    // 延时1秒后继续下一次数据采集
    osDelay(1000);
  }
}
