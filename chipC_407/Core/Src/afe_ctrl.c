#include "afe_ctrl.h"
#include <math.h>

extern DAC_HandleTypeDef hdac;

/* 7 档量程表（覆盖 0~15Vpp 大信号至毫伏级小信号，按实板电阻与开关真值微调） */
static AFE_RangeConfig_t s_ranges[] = {
    // label    sw_a  sw_b  atten_gain  vca_db  cal_gain  cal_offset
    { " 30V ",   1,    0,     0.10f,     0.0f,   1.000f,    0.000f }, // 0: 0.10x  (安全峰值 ±32V)
    { " 10V ",   1,    0,     0.10f,    10.0f,   1.000f,    0.000f }, // 1: 0.316x (安全峰值 ±10.1V)
    { "  3V ",   0,    1,     1.00f,     0.0f,   1.000f,    0.000f }, // 2: 1.00x  (安全峰值 ±3.2V)
    { "  1V ",   0,    1,     1.00f,    10.0f,   1.000f,    0.000f }, // 3: 3.162x (安全峰值 ±1.01V)
    { "300mV",   0,    1,     1.00f,    20.0f,   1.000f,    0.000f }, // 4: 10.0x  (安全峰值 ±320mV)
    { "100mV",   0,    1,     1.00f,    30.0f,   1.000f,    0.000f }, // 5: 31.62x (安全峰值 ±101mV)
    { " 30mV",   0,    1,     1.00f,    40.0f,   1.000f,    0.000f }, // 6: 100.0x (安全峰值 ±32mV)
};

#define AFE_RANGE_NUM   ((uint8_t)(sizeof(s_ranges) / sizeof(s_ranges[0])))

static uint8_t s_cur_range  = 0;
static uint8_t s_auto_range = 1;
static float   s_gain_cache[AFE_RANGE_NUM];

static float AFE_CalcRangeGain(uint8_t idx)
{
    return s_ranges[idx].atten_gain * powf(10.0f, s_ranges[idx].vca_db / 20.0f);
}

static void AFE_SetVcaGainDb(float gain_db)
{
    if (gain_db < 0.0f)  gain_db = 0.0f;
    if (gain_db > 40.0f) gain_db = 40.0f;

    float vg = gain_db / AFE_VCA_DB_PER_V;
    if (vg > AFE_VCA_MAX_VG_V) vg = AFE_VCA_MAX_VG_V;

    uint32_t code = (uint32_t)((vg / AFE_VDDA_V) * 4095.0f + 0.5f);
    if (code > 4095U) code = 4095U;

    HAL_DAC_SetValue(&hdac, DAC_CHANNEL_2, DAC_ALIGN_12B_R, code);
}

void AFE_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    AFE_SW_A_CLK_ENABLE();
    AFE_SW_B_CLK_ENABLE();

    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;

    gpio.Pin = AFE_SW_A_Pin;
    HAL_GPIO_Init(AFE_SW_A_GPIO_Port, &gpio);

    gpio.Pin = AFE_SW_B_Pin;
    HAL_GPIO_Init(AFE_SW_B_GPIO_Port, &gpio);

    for (uint8_t i = 0; i < AFE_RANGE_NUM; i++) {
        s_gain_cache[i] = AFE_CalcRangeGain(i);
    }

    HAL_DAC_Start(&hdac, DAC_CHANNEL_2);
    AFE_SetRange(0); // 上电默认最高量程，防大信号冲击
}

void AFE_SetRange(uint8_t idx)
{
    if (idx >= AFE_RANGE_NUM) idx = AFE_RANGE_NUM - 1;
    s_cur_range = idx;

    const AFE_RangeConfig_t *cfg = &s_ranges[idx];
    HAL_GPIO_WritePin(AFE_SW_A_GPIO_Port, AFE_SW_A_Pin, cfg->sw_a ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(AFE_SW_B_GPIO_Port, AFE_SW_B_Pin, cfg->sw_b ? GPIO_PIN_SET : GPIO_PIN_RESET);
    AFE_SetVcaGainDb(cfg->vca_db);
}

uint8_t     AFE_GetRange(void)      { return s_cur_range; }
uint8_t     AFE_GetRangeCount(void) { return AFE_RANGE_NUM; }
void        AFE_SetAutoMode(uint8_t enable) { s_auto_range = enable ? 1 : 0; }
uint8_t     AFE_IsAutoMode(void)    { return s_auto_range; }
float       AFE_GetTotalGain(void)  { return s_gain_cache[s_cur_range]; }
const char *AFE_GetRangeLabel(void) { return s_ranges[s_cur_range].label; }

void AFE_RangeStepUp(void)
{
    s_auto_range = 0;
    if (s_cur_range > 0) AFE_SetRange(s_cur_range - 1);
}

void AFE_RangeStepDown(void)
{
    s_auto_range = 0;
    if (s_cur_range + 1 < AFE_RANGE_NUM) AFE_SetRange(s_cur_range + 1);
}

float AFE_RawToInputVoltage(float raw)
{
    const AFE_RangeConfig_t *cfg = &s_ranges[s_cur_range];
    float v_adc = ((raw - AFE_ADC_ZERO_CODE) / 2048.0f) * AFE_ADC_HALF_FS_V;
    float v_in  = (v_adc - AFE_DC_BIAS_V) / s_gain_cache[s_cur_range];
    return v_in * cfg->cal_gain + cfg->cal_offset;
}

int32_t AFE_GetZeroCode(void)
{
    return (int32_t)(AFE_ADC_ZERO_CODE + (AFE_DC_BIAS_V / AFE_ADC_HALF_FS_V) * 2048.0f + 0.5f);
}

uint8_t AFE_AutoRangeUpdate(uint16_t raw_min, uint16_t raw_max)
{
    if (!s_auto_range) return 0;

    float v_adc_max = (((float)raw_max - AFE_ADC_ZERO_CODE) / 2048.0f) * AFE_ADC_HALF_FS_V - AFE_DC_BIAS_V;
    float v_adc_min = (((float)raw_min - AFE_ADC_ZERO_CODE) / 2048.0f) * AFE_ADC_HALF_FS_V - AFE_DC_BIAS_V;
    float v_adc_peak = fmaxf(fabsf(v_adc_max), fabsf(v_adc_min));

    // 1. 单边峰值超过前端安全线性区，立即退回更大量程（降增益）
    if (v_adc_peak >= AFE_SAFE_ADC_PEAK_V && s_cur_range > 0) {
        AFE_SetRange(s_cur_range - 1);
        return 1;
    }

    // 2. 预判切入下一档后的峰值仍低于安全区 75%（含 25% 滞回防抖），才切入更小量程
    if (s_cur_range + 1 < AFE_RANGE_NUM) {
        float next_ratio = s_gain_cache[s_cur_range + 1] / s_gain_cache[s_cur_range];
        if (v_adc_peak * next_ratio < AFE_SAFE_ADC_PEAK_V * 0.75f) {
            AFE_SetRange(s_cur_range + 1);
            return 1;
        }
    }

    return 0;
}