//
// Created by keysk on 2025/11/20.
//

#include "farmState.h"

// 全局变量定义
FarmState farmState;        // 当前农场环境状态，由SensorTask定期更新
FarmSafeRange farmSafeRange; // 环境安全范围阈值，用户可通过界面修改
uint8_t pumpResetRequested = 0U;
/**
 * @brief 初始化环境安全范围阈值
 * 
 * 设置默认的安全范围值，在系统启动时调用一次
 * 这些值仅为工程初始设置，实际使用时需要根据设备和需求调整
 * 
 * 默认值说明：
 * - 温度范围：15-30℃
 * - 湿度范围：20-70%
 * - 土壤湿度相对指标：20-80
 * - 光照强度：30-800 lx
 * - 降雨相对指标上限：80
 */
void EnvSafeRange_Init() {
  // 温度范围：15-30摄氏度
  farmSafeRange.minTemperature = 15;
  farmSafeRange.maxTemperature = 30;
  
  // 湿度范围：20-70%
  farmSafeRange.minHumidity = 20;
  farmSafeRange.maxHumidity = 70;
  
  // 土壤湿度范围：20-80%
  farmSafeRange.minSoilMoisture = 20;
  farmSafeRange.maxSoilMoisture = 80;
  
  // 光照强度范围：30-800勒克斯
  farmSafeRange.minLightIntensity = 30;
  farmSafeRange.maxLightIntensity = 800;
  
  // 最大降雨量阈值：80%
  farmSafeRange.maxRainGauge = 80;
}
