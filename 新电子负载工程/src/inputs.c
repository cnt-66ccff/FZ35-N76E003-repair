#include "fz35.h"

/* Rotary encoder (A=P0.1, B=P0.0, push=P1.0) and tactile key (P1.1).
 * None of them has a hardware filter, so everything is debounced in software. */

static uint8_t enc_prev_state;
static int8_t  enc_phase;       /* raw quadrature transitions, 4 per detent */
static int8_t  enc_accum;
static uint8_t enc_fast;
static uint32_t enc_last_ms;

static uint8_t encsw_raw;       /* 1 = pressed */
static uint8_t encsw_stable;
static uint8_t encsw_cnt;
static uint32_t encsw_down_ms;
static uint8_t encsw_long_fired;

static uint8_t key_stable;
static uint8_t key_cnt;
static uint8_t key_click;

static uint8_t enc_click;
static uint8_t enc_long;

void inputs_init(void)
{
    PIN_ENC_A = 1;
    PIN_ENC_B = 1;
    PIN_ENC_SW = 1;
    PIN_KEY = 1;

    P0M1 &= ~0x03u; P0M2 &= ~0x03u;     /* P0.0/P0.1 quasi */
    P1M1 &= ~0x03u; P1M2 &= ~0x03u;     /* P1.0/P1.1 quasi */

    enc_prev_state = (uint8_t)((PIN_ENC_A ? 2u : 0u) | (PIN_ENC_B ? 1u : 0u));
    enc_phase = 0;
    enc_accum = 0;
    enc_fast = 0;
    enc_last_ms = 0;

    encsw_raw = 0; encsw_stable = 0; encsw_cnt = 0; encsw_long_fired = 0;
    key_stable = 0; key_cnt = 0; key_click = 0;
    enc_click = 0; enc_long = 0;
}

/* Call every main-loop pass: full 4-state quadrature decoder. */
void inputs_encoder_poll(uint32_t ms_now)
{
    static const int8_t code quad_table[16] = {
        0, +1, -1, 0,
        -1, 0, 0, +1,
        +1, 0, 0, -1,
        0, -1, +1, 0
    };
    uint8_t cur = (uint8_t)((PIN_ENC_A ? 2u : 0u) | (PIN_ENC_B ? 1u : 0u));
    int8_t d;

    if (cur == enc_prev_state) return;

    d = quad_table[(uint8_t)((enc_prev_state << 2) | cur)];
    enc_prev_state = cur;
    if (d == 0) return;

#if ENC_DIR_INVERT
    d = (int8_t)(-d);
#endif
    /* One mechanical detent produces a full 4-state cycle; emit one
     * step per cycle so a single detent cannot trigger multiple times. */
    enc_phase = (int8_t)(enc_phase + d);
    if (enc_phase >= 4) {
        enc_phase = (int8_t)(enc_phase - 4);
        enc_accum = (int8_t)(enc_accum + 1);
    } else if (enc_phase <= -4) {
        enc_phase = (int8_t)(enc_phase + 4);
        enc_accum = (int8_t)(enc_accum - 1);
    } else {
        return;
    }
    enc_fast = ((uint32_t)(ms_now - enc_last_ms) <= ENC_FAST_MS) ? 1u : 0u;
    enc_last_ms = ms_now;
}

/* Call once per 1 ms tick: button debounce and long-press detection. */
void inputs_1ms(uint32_t ms_now)
{
    uint8_t pressed;

    /* encoder push button, active low */
    pressed = (PIN_ENC_SW == 0) ? 1u : 0u;
    if (pressed != encsw_raw) {
        encsw_raw = pressed;
        encsw_cnt = 0;
    } else if (encsw_cnt < 30u) {
        encsw_cnt++;
    }

    if (encsw_raw != encsw_stable && encsw_cnt >= 20u) {
        encsw_stable = encsw_raw;
        encsw_cnt = 0;
        if (encsw_stable) {
            encsw_down_ms = ms_now;
            encsw_long_fired = 0;
        } else if (!encsw_long_fired) {
            enc_click = 1u;              /* released before 2 s -> short click */
        }
    }

    if (encsw_stable && !encsw_long_fired &&
        (uint32_t)(ms_now - encsw_down_ms) >= ENC_LONG_MS) {
        encsw_long_fired = 1u;
        enc_long = 1u;
    }

    /* tactile on/off key, active low; event on press */
    pressed = (PIN_KEY == 0) ? 1u : 0u;
    if (pressed != key_stable) {
        if (key_cnt < 30u) key_cnt++;
        if (key_cnt >= 20u) {
            key_stable = pressed;
            key_cnt = 0;
            if (key_stable) key_click = 1u;
        }
    } else {
        key_cnt = 0;
    }
}

uint8_t inputs_take_encoder(int8_t *steps, uint8_t *fast)
{
    if (enc_accum == 0) return 0;
    *steps = enc_accum;
    *fast = enc_fast;
    enc_accum = 0;
    return 1;
}

uint8_t inputs_take_key_click(void)
{
    uint8_t e = key_click;
    key_click = 0;
    return e;
}

uint8_t inputs_take_enc_click(void)
{
    uint8_t e = enc_click;
    enc_click = 0;
    return e;
}

uint8_t inputs_take_enc_long(void)
{
    uint8_t e = enc_long;
    enc_long = 0;
    return e;
}