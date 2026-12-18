#include "board.h"

static uint16_t adc_raw(uint8_t ch)
{
    ADCCON0 = ch;           /* select channel, clear ADCF/ADCS */
    ADCF = 0;
    ADCS = 1;
    while (ADCF == 0) {
        ;
    }
    return ((uint16_t)ADCRH << 4) | (ADCRL & 0x0Fu);
}

void adc_init(void)
{
    /* P1.7 (AIN0) / P3.0 (AIN1): input-only high impedance */
    P1M1 |= 0x80u; P1M2 &= ~0x80u;
    P3M1 |= 0x01u; P3M2 &= ~0x01u;

    AINDIDS |= 0x03u;       /* disable digital input buffer on AIN0/AIN1 */
    ADCCON1 |= 0x01u;       /* ADCEN */
}

uint16_t adc_read_avg(uint8_t ch, uint8_t samples)
{
    uint8_t i;
    uint32_t sum = 0;

    ADCCON0 = ch;
    for (i = 0; i < 3u; i++) {      /* discard first conversions */
        (void)adc_raw(ch);
    }
    for (i = 0; i < samples; i++) {
        sum += adc_raw(ch);
    }
    return (uint16_t)(sum / samples);
}