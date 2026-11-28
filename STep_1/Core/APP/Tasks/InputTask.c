/**
 * @file InputTask.c
 * @brief 用户输入处理任务
 * 
 * 本任务负责：
 * 1. 轮询按键输入（KEY1、KEY2、KEY3）
 * 2. 检测旋钮旋转方向
 * 3. 根据输入控制页面切换和阈值编辑
 * 
 * 任务优先级：osPriorityHigh（高优先级，保证用户输入响应及时）
 * 每轮末尾延时 10 tick，实际检测间隔包含处理和消抖时间
 * 
 * 用户交互逻辑：
 * - KEY1：循环切换首页、阈值设置页和控制页
 * - KEY2：切换自动/手动模式
 * - KEY3：在阈值页切换浏览/编辑，在手动控制页切换选中项的请求
 * - 旋钮左旋/右旋：
 *   - 浏览模式：切换选中的阈值项
 *   - 编辑模式：减小/增大当前选中项的值
 */

#include "cmsis_os2.h"
#include "global/farmState.h"
#include "global/screen.h"
#include "key/key.h"
#include "knob/knob.h"
#include <stdint.h>
#include "ControlTask.h"

/**
 * @brief 编辑阈值数值
 * 
 * 根据编辑索引和方向修改对应的阈值参数
 * 修改时会进行边界检查，确保：
 * - 最小值不超过最大值
 * - 最大值不小于最小值
 * - 数值在合理范围内
 * 
 * @param index 要编辑的阈值项索引（RangeEditIndex枚举值）
 * @param direction 修改方向：-1表示减小，1表示增大
 * 
 * @note 
 * - 浮点数类型（温度、湿度）每次调整0.1
 * - 整数类型（土壤湿度、光照、降雨量）每次调整1
 */
void EditRangeValue(RangeEditIndex index, int8_t direction) {
  switch (index) {
  case RANGE_EDIT_TEMPERATURE_MIN:
    // 最小温度：每次调整0.1℃，且不能超过最大温度
    if (farmSafeRange.minTemperature + 0.1 * direction < farmSafeRange.maxTemperature) {
      farmSafeRange.minTemperature += 0.1 * direction;
    }
    break;
    
  case RANGE_EDIT_TEMPERATURE_MAX:
    // 最大温度：每次调整0.1℃，且不能低于最小温度
    if (farmSafeRange.maxTemperature + 0.1 * direction > farmSafeRange.minTemperature) {
      farmSafeRange.maxTemperature += 0.1 * direction;
    }
    break;
    
  case RANGE_EDIT_HUMIDITY_MIN:
    // 最小湿度：每次调整0.1%，且不能超过最大湿度
    if (farmSafeRange.minHumidity + 0.1 * direction < farmSafeRange.maxHumidity) {
      farmSafeRange.minHumidity += 0.1 * direction;
    }
    break;
    
  case RANGE_EDIT_HUMIDITY_MAX:
    // 最大湿度：每次调整0.1%，且不能低于最小湿度
    if (farmSafeRange.maxHumidity + 0.1 * direction > farmSafeRange.minHumidity) {
      farmSafeRange.maxHumidity += 0.1 * direction;
    }
    break;
    
  case RANGE_EDIT_RAIN_GAUGE_MAX:
    // 最大降雨量：每次调整1%，范围0-100%
    if (farmSafeRange.maxRainGauge + direction > 0 && farmSafeRange.maxRainGauge + direction < 100) {
      farmSafeRange.maxRainGauge += direction;
    }
    break;
    
  case RANGE_EDIT_SOIL_MOISTURE_MIN:
    // 最小土壤湿度：每次调整1%，范围0-100%，且不能超过最大土壤湿度
    if (farmSafeRange.minSoilMoisture + direction < farmSafeRange.maxSoilMoisture
      && farmSafeRange.minSoilMoisture + direction > 0
    ) {
      farmSafeRange.minSoilMoisture += direction;
    }
    break;
    
  case RANGE_EDIT_SOIL_MOISTURE_MAX:
    // 最大土壤湿度：每次调整1%，范围0-100%，且不能低于最小土壤湿度
    if (farmSafeRange.maxSoilMoisture + direction > farmSafeRange.minSoilMoisture
      && farmSafeRange.maxSoilMoisture + direction < 100
    ) {
      farmSafeRange.maxSoilMoisture += direction;
    }
    break;
    
  case RANGE_EDIT_LIGHT_INTENSITY_MIN:
    // 最小光照强度：每次调整1 lx，范围0-10000 lx，且不能超过最大光照强度
    if (farmSafeRange.minLightIntensity + direction < farmSafeRange.maxLightIntensity
      && farmSafeRange.minLightIntensity + direction > 0
    ) {
      farmSafeRange.minLightIntensity += direction;
    }
    break;
    
  case RANGE_EDIT_LIGHT_INTENSITY_MAX:
    // 最大光照强度：每次调整1 lx，范围0-10000 lx，且不能低于最小光照强度
    if (farmSafeRange.maxLightIntensity + direction > farmSafeRange.minLightIntensity
      && farmSafeRange.maxLightIntensity + direction < 10000
    ) {
      farmSafeRange.maxLightIntensity += direction;
    }
    break;
    
  default:
    break;
  }
}

/**
 * @brief 输入任务主函数
 * 
 * 任务执行流程：
 * 1. 初始化旋钮（按键由任务轮询 GPIO 电平）
 * 2. 进入主循环：
 *    - 检测KEY1按下：切换页面
 *    - 在阈值设置页时：
 *      * 检测KEY3按下：切换浏览/编辑模式
 *      * 检测旋钮旋转：
 *        - 浏览模式：切换选中的阈值项
 *        - 编辑模式：修改当前选中项的值
 *    - 延时10ms后继续下一次检测
 * 
 * @param argument 任务参数（未使用）
 * 
 * @note 
 * - 任务优先级较高，保证用户输入响应及时
 * - 每轮末尾延时 10 tick；实际间隔还包括按键消抖和任务调度时间
 */
void StartInputTask(void *argument) {
  // 初始化旋钮（用于检测旋转方向）
  Knob_Init();
  uint8_t resetArmed = 0U;
  uint8_t resetTiming = 0U;
  uint32_t resetStartTick = 0U;
  // 主循环：持续检测用户输入
  for (;;) {
    // 检测 KEY1 按下：循环切换页面
    if (isKey1Clicked()) {
      ScreenPage_NextPage();
    }

    if (isKey2Clicked()) {
      osMutexAcquire(FarmStateMutexHandle, osWaitForever);

      if (g_controlMode == CONTROL_MODE_AUTO) {
        g_controlMode = CONTROL_MODE_MANUAL;
      } else {
        g_controlMode = CONTROL_MODE_AUTO;
      }

      osMutexRelease(FarmStateMutexHandle);
    }
    if (pageIndex == PAGE_HOME) {
      uint8_t fault;

      osMutexAcquire(FarmStateMutexHandle, osWaitForever);
      fault = farmState.pumpFault;
      osMutexRelease(FarmStateMutexHandle);

      if (!fault) {
        resetArmed = 0U;
        resetTiming = 0U;
      } else if (HAL_GPIO_ReadPin(KEY3_GPIO_Port, KEY3_Pin) == GPIO_PIN_SET) {
        resetArmed = 1U;
        resetTiming = 0U;
      } else if (resetArmed) {
        uint32_t now = osKernelGetTickCount();
        if (!resetTiming) {
          resetStartTick = now;
          resetTiming = 1U;
        } else if (now - resetStartTick >= 3U * osKernelGetTickFreq()) {
          osMutexAcquire(FarmStateMutexHandle, osWaitForever);
          if (farmState.pumpFault) {
            pumpResetRequested = 1U;
          }
          osMutexRelease(FarmStateMutexHandle);
          resetArmed = 0U;
          resetTiming = 0U;
        }
      }
    } else {
      resetArmed = 0U;
      resetTiming = 0U;
    }

    // 在阈值设置页时，处理阈值编辑相关输入
    if (pageIndex == PAGE_RANGE) {
      // 检测KEY3按下：切换浏览/编辑模式
      if (isKey3Clicked()) {
        RangeEditState_Toggle();
      }
      // 检测旋钮旋转方向
      KnobDirection direction = Knob_IsRotating();
      
      if (rangeEditState == RANGE_EDIT_STATE_NORMAL) {
        // 浏览模式：通过旋钮切换选中的阈值项
        if (direction == KNOB_DIR_LEFT) {
          RangeEditIndex_Prev(); // 左旋：切换到上一个阈值项
        } else if (direction == KNOB_DIR_RIGHT) {
          RangeEditIndex_Next(); // 右旋：切换到下一个阈值项
        }
      } else if (rangeEditState == RANGE_EDIT_STATE_EDITING) {
        // 编辑模式：通过旋钮修改当前选中阈值项的值
        if (direction == KNOB_DIR_LEFT) {
          // 左旋：减小值
          osMutexAcquire(FarmStateMutexHandle, osWaitForever);
          EditRangeValue(rangeEditIndex, -1);
          osMutexRelease(FarmStateMutexHandle);
        } else if (direction == KNOB_DIR_RIGHT) {
          // 右旋：增大值
          osMutexAcquire(FarmStateMutexHandle, osWaitForever);
          EditRangeValue(rangeEditIndex, 1);
          osMutexRelease(FarmStateMutexHandle);
        }
      }
    }
     if (pageIndex == PAGE_CONTROL)
     {
      if (g_controlMode == CONTROL_MODE_MANUAL && isKey3Clicked()) {

        osMutexAcquire(FarmStateMutexHandle, osWaitForever);
        if (controlItem == CONTROL_ITEM_FAN) {
          g_manualFanOn = (uint8_t)!g_manualFanOn;
        } else {
          g_manualLightOn = (uint8_t)!g_manualLightOn;
        }
        osMutexRelease(FarmStateMutexHandle);
        
      }

      KnobDirection direction = Knob_IsRotating();
      if (direction == KNOB_DIR_LEFT) {
        ControlItem_Prev();
      } else if (direction == KNOB_DIR_RIGHT) {
        ControlItem_Next();
      }
    }
    // 延时10ms后继续下一次输入检测
    osDelay(10);
  }
}
