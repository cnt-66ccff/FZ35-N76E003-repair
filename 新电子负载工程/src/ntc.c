#include "board.h"

/* ADC counts of NTC divider for -20..130 C in 5 C steps.
 * R = 10k * exp(B * (1/T - 1/298.15)), counts = 4095 * R / (10k + R).
 * AIN0 is the upper node (3.3V - 10k - NTC - GND), so counts fall with T. */
static const uint16_t code ntc_table[] = {
    3632, 3512, 3373, 3216, 3042, 2854, 2657, 2454, 2249, 2048,
    1852, 1667, 1493, 1333, 1187, 1054, 935, 829, 735, 652,
    579, 514, 457, 407, 363, 325, 291, 261, 235, 211,
    191
};

#define NTC_T_MIN   (-200)   /* 0.1 C */
#define NTC_T_STEP  50       /* 5.0 C */
#define NTC_N       (sizeof(ntc_table) / sizeof(ntc_table[0]))

/* Returns temperature in 0.1 C, clamped to -200..1300 */
int16_t ntc_adc_to_deciC(uint16_t adc)
{
    uint8_t i;
    uint16_t hi, lo;

    if (adc >= ntc_table[0]) return NTC_T_MIN;
    if (adc <= ntc_table[NTC_N - 1]) return NTC_T_MIN + (int16_t)(NTC_T_STEP * (NTC_N - 1));

    for (i = 0; i + 1u < NTC_N; i++) {
        hi = ntc_table[i];
        lo = ntc_table[i + 1u];
        if (adc >= lo) {
            int32_t base = NTC_T_MIN + (int32_t)NTC_T_STEP * i;
            int32_t frac = ((int32_t)(hi - adc) * NTC_T_STEP) / (int32_t)(hi - lo);
            return (int16_t)(base + frac);
        }
    }
    return NTC_T_MIN + (int16_t)(NTC_T_STEP * (NTC_N - 1));
}