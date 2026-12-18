#ifndef FZ35_H
#define FZ35_H

#include "board.h"

/* ---- settings (settings.c) ---- */
typedef struct {
    uint16_t set_ma;       /* target load current, mA */
    uint8_t  load_on;      /* saved on/off state */
    uint8_t  step_idx;     /* F-0: 0=1mA 1=10mA 2=100mA */
    uint16_t ovp_mv;       /* F-1 */
    uint16_t ocp_ma;       /* F-2 */
    uint16_t opp_mw;       /* F-3 */
    uint16_t lvp_mv;       /* F-4 */
    uint16_t cur_pwm[3];   /* C-2/3/4 calibration @100mA, 1000mA, 5000mA */
    uint32_t v_scale_q16;  /* C-1: mV per ADC count * 65536 */
} settings_t;

#define OVP_DEFAULT_MV   25200u
#define OCP_DEFAULT_MA   5100u
#define OPP_DEFAULT_MW   35000u
#define LVP_DEFAULT_MV   1500u
#define SET_DEFAULT_MA   1000u
#define V_SCALE_DEFAULT  580941UL
#define CUR_PWM_DEFAULT_100   149u
#define CUR_PWM_DEFAULT_1000  1493u
#define CUR_PWM_DEFAULT_5000  7466u

extern settings_t g_cfg;

void settings_load(void);
void settings_save(void);
uint16_t settings_current_to_pwm(uint16_t ma);
uint16_t settings_ovp_to_dac(uint16_t ovp_mv);

/* ---- clock / timer / pwm / adc / ntc ---- */
void clock_init(void);
void timer0_init(void);
extern volatile uint8_t g_tick_1ms;

void pwm_init(void);
void pwm_set_load(uint16_t duty);
void pwm_set_ovp_dac(uint16_t duty);
void pwm_fan(uint8_t on);

void adc_init(void);
uint16_t adc_read_avg(uint8_t ch, uint8_t samples);

int16_t ntc_adc_to_deciC(uint16_t adc);

/* ---- uart (uart.c) ---- */
void uart_init(void);
void uart_putc(uint8_t c);
void uart_puts(char code *s);
void uart_put_u32(uint32_t v);
void uart_put_pad(uint32_t v, uint8_t width);
void uart_put_mv(uint16_t mv);     /* 25.20 */
void uart_put_ma(uint16_t ma);     /* 1.000 */
#define OVP_MIN_MV   1000u
#define OVP_MAX_MV   35000u
#define OCP_MIN_MA   100u
#define OCP_MAX_MA   6000u
#define OPP_MIN_MW   1000u
#define OPP_MAX_MW   60000u
#define LVP_MIN_MV   500u
#define LVP_MAX_MV   30000u

void uart_put_mw(uint32_t mw);     /* 35.00 */
void uart_put_deci(int16_t deci);  /* 25.3 / -5.2 */

/* global 1 ms counter maintained by main */
extern uint32_t g_ms_now;

/* ---- inputs (inputs.c) ---- */
#define ENC_LONG_MS   2000u
#define ENC_FAST_MS   60u

void inputs_init(void);
void inputs_encoder_poll(uint32_t ms_now);
void inputs_1ms(uint32_t ms_now);
uint8_t inputs_take_encoder(int8_t *steps, uint8_t *fast);
uint8_t inputs_take_key_click(void);
uint8_t inputs_take_enc_click(void);
uint8_t inputs_take_enc_long(void);

/* ---- display (display.c) ---- */
enum {
    ICON_IN = 0, ICON_OUT, ICON_SET, ICON_C,
    ICON_V, ICON_W, ICON_PCT, ICON_A, ICON_h, ICON_COLON
};

void display_init(void);
void display_clear(void);
void display_flush(void);
void display_icon(uint8_t icon, uint8_t on);
void display_text(uint8_t row, char code *s);
void display_num(uint8_t row, uint16_t v, uint8_t decimals);
void display_temp(int16_t deci);

#endif