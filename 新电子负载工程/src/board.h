#ifndef FZ35_BOARD_H
#define FZ35_BOARD_H

#include <N76E003.h>

typedef unsigned char  uint8_t;
typedef unsigned int   uint16_t;
typedef unsigned long  uint32_t;
typedef signed char    int8_t;
typedef signed int     int16_t;
typedef signed long    int32_t;

#define FSYS_HZ          16600000UL

/* Load current PWM (PWM2 -> P0.5), hardware OVP DAC (PWM3 -> P0.4),
 * fan (PWM5 -> P1.5).  1600 Hz, 16-bit PWM period. */
#define PWM_FREQ_HZ      1600UL
#define PWM_PERIOD       10375UL
#define PWM_PERIOD_REG   (PWM_PERIOD - 1UL)

/* Pins */
sbit PIN_ENC_A  = P0^1;
sbit PIN_ENC_B  = P0^0;
sbit PIN_ENC_SW = P1^0;
sbit PIN_KEY    = P1^1;

sbit PIN_HT_DATA = P1^4;
sbit PIN_HT_WR   = P1^3;
sbit PIN_HT_CS   = P1^2;

/* ADC */
#define ADC_CH_NTC        0x00u   /* AIN0, P1.7 */
#define ADC_CH_VOLT       0x01u   /* AIN1, P3.0 */

/* Hardware parameters (see 参数.md) */
#define V_DIV_RATIO       11u     /* (100k + 10k) / 10k */
#define SHUNT_MOHM        25u     /* 25 mOhm current shunt */
#define DAC_DIV_RATIO     19u     /* 18k / 1k -> 1/19 */
#define VADC_NOM_MV       3300u
#define ADC_FULL_SCALE    4095u

/* Data flash */
#define CFG_FLASH_ADDR    0x4700u

/* Set to 1 if clockwise rotation decreases the value on this board */
#define ENC_DIR_INVERT 1

/* NTC: 3.3V - 10k - NTC - GND, R0 = 10k @ 25C, B = 3455 */
#define NTC_R0            10000u
#define NTC_B             3455

#endif