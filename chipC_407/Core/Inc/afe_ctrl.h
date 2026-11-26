#ifndef __AFE_CTRL_H
#define __AFE_CTRL_H

#include "main.h"

#include <stdint.h>

/* ==================== 1. 硬件引脚与电气参数（按实板修改） ==================== */
#define AFE_SW_A_CLK_ENABLE()   __HAL_RCC_GPIOC_CLK_ENABLE()
#define AFE_SW_A_GPIO_Port      GPIOB
#define AFE_SW_A_Pin            GPIO_PIN_0

#define AFE_SW_B_CLK_ENABLE()   __HAL_RCC_GPIOC_CLK_ENABLE()
#define AFE_SW_B_GPIO_Port      GPIOE
#define AFE_SW_B_Pin            GPIO_PIN_8

// VCA821 (0~40dB 线性dB版): G(dB) = 20 * Vg (0V -> 0dB, 2.0V -> 40dB)
#define AFE_VDDA_V              3.30f   // S TM32 DAC 参考电压 VDDA
#define AFE_VCA_DB_PER_V        20.0f   //  /
#define AFE_VCA_MAX_VG_V        2.00f   // 40dB 上限控制电压

// AD9226 与前端线性裕量参数
#define AFE_ADC_ZERO_CODE       2048.0f // ADC 0V 对应码值
#define AFE_ADC_HALF_FS_V       5.00f   // AD9226 半满幅 (±5V模块填 5.0f)
#define AFE_DC_BIAS_V           0.00f   // 调理级额外直流偏置 (短接输入实测填零点)
#define AFE_SAFE_ADC_PEAK_V     3.20f   // ±5V供电下 VCA821/OPA690 不削顶安全峰值

/* ==================== 2. 档位配置与对外接口 ==================== */
typedef struct {
    const char *label;      // 档位标识
    uint8_t sw_a;           // SW_A 控制电平
    uint8_t sw_b;           // SW_B 控制电平
    float atten_gain;       // 前端衰减/固定增益 (10:1填 0.1f, 直通填 1.0f)
    float vca_db;           // VCA821 增益 (0.0f ~ 40.0f dB)
    float cal_gain;         // 两点校准斜率 (默认 1.0f)
    float cal_offset;       // 两点校准零偏 V (默认 0.0f)
} AFE_RangeConfig_t;

void        AFE_Init(void);
void        AFE_SetRange(uint8_t idx);
uint8_t     AFE_GetRange(void);
uint8_t     AFE_GetRangeCount(void);

void        AFE_SetAutoMode(uint8_t enable);
uint8_t     AFE_IsAutoMode(void);
void        AFE_RangeStepUp(void);      // 增大量程 (降增益，防削顶)
void        AFE_RangeStepDown(void);    // 减小量程 (升增益，测小信号)

float       AFE_RawToInputVoltage(float raw);
float       AFE_GetTotalGain(void);
int32_t     AFE_GetZeroCode(void);
const char *AFE_GetRangeLabel(void);

/**
 * @brief 自动换挡判决（传入中值滤波后的极值码值）
 * @return 1: 已换挡需重新采样; 0: 档位不变
 */
uint8_t     AFE_AutoRangeUpdate(uint16_t raw_min, uint16_t raw_max);

#endif