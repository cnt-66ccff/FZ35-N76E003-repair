#include "board.h"

/* PWM2 (P0.5): load current DAC, PWM3 (P0.4): hardware OVP DAC,
 * PWM5 (P1.5): fan (100% high = on).  All share one 16-bit period. */

void pwm_init(void)
{
    PWMPH = (uint8_t)(PWM_PERIOD_REG >> 8);
    PWMPL = (uint8_t)(PWM_PERIOD_REG & 0xFFu);

    PWM2H = 0x00u; PWM2L = 0x00u;   /* load current = 0 */
    PWM3H = 0x00u; PWM3L = 0x00u;   /* OVP DAC = 0 */

    CLRPWM = 1;

    /* Route PWM2/PWM3/PWM5 to P0.5/P0.4/P1.5 (PIOCON1 is page 1) */
    EA = 0;
    TA = 0xAA; TA = 0x55;
    SFRS = 1;
    PIOCON1 = 0x2Cu;                /* PIO15 | PIO13 | PIO12 */
    PWM5H = 0x00u; PWM5L = 0x00u;   /* fan off */
    TA = 0xAA; TA = 0x55;
    SFRS = 0;
    EA = 1;

    PWMRUN = 1;
    LOAD = 1;
}

void pwm_set_load(uint16_t duty)
{
    if (duty > PWM_PERIOD_REG) duty = PWM_PERIOD_REG;
    PWM2H = (uint8_t)(duty >> 8);
    PWM2L = (uint8_t)(duty & 0xFFu);
    LOAD = 1;
}

void pwm_set_ovp_dac(uint16_t duty)
{
    if (duty > PWM_PERIOD_REG) duty = PWM_PERIOD_REG;
    PWM3H = (uint8_t)(duty >> 8);
    PWM3L = (uint8_t)(duty & 0xFFu);
    LOAD = 1;
}

void pwm_fan(uint8_t on)
{
    uint16_t duty = on ? PWM_PERIOD : 0u;

    EA = 0;
    TA = 0xAA; TA = 0x55;
    SFRS = 1;
    PWM5H = (uint8_t)(duty >> 8);
    PWM5L = (uint8_t)(duty & 0xFFu);
    TA = 0xAA; TA = 0x55;
    SFRS = 0;
    EA = 1;
    LOAD = 1;
}