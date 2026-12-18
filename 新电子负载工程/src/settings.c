#include "fz35.h"

/* Persistent settings live in the last 128-byte page of APROM (data flash).
 * Layout (26 bytes):
 *  0      magic 0xA5        1  magic 0x5A        2  version 0x01
 *  3      flags (bit0 load_on)
 *  4..5   set_ma             6      step_idx
 *  7..8   ovp_mv             9..10  ocp_ma
 *  11..12 opp_mw             13..14 lvp_mv
 *  15..16 cur_pwm[0]         17..18 cur_pwm[1]   19..20 cur_pwm[2]
 *  21..24 v_scale_q16        25     checksum (sum of bytes 0..24) */
volatile uint8_t code g_flash[128] _at_ 0x4700;

settings_t g_cfg;

#define CFG_IMAGE_LEN 25u   /* bytes covered by checksum */
#define CFG_TOTAL_LEN 26u
#define CFG_VERSION   0x01u

static uint8_t xdata img[CFG_TOTAL_LEN];

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)(v >> 8);
}

static uint16_t get16(uint8_t i)
{
    return (uint16_t)g_flash[i] | ((uint16_t)g_flash[i + 1u] << 8);
}

static void settings_defaults(void)
{
    g_cfg.set_ma      = SET_DEFAULT_MA;
    g_cfg.load_on     = 0u;
    g_cfg.step_idx    = 0u;
    g_cfg.ovp_mv      = OVP_DEFAULT_MV;
    g_cfg.ocp_ma      = OCP_DEFAULT_MA;
    g_cfg.opp_mw      = OPP_DEFAULT_MW;
    g_cfg.lvp_mv      = LVP_DEFAULT_MV;
    g_cfg.cur_pwm[0]  = CUR_PWM_DEFAULT_100;
    g_cfg.cur_pwm[1]  = CUR_PWM_DEFAULT_1000;
    g_cfg.cur_pwm[2]  = CUR_PWM_DEFAULT_5000;
    g_cfg.v_scale_q16 = V_SCALE_DEFAULT;
}

static uint16_t clamp_u16(uint16_t v, uint16_t lo, uint16_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void settings_sanitize(void)
{
    uint8_t i;

    g_cfg.load_on  = g_cfg.load_on ? 1u : 0u;
    if (g_cfg.step_idx > 2u) g_cfg.step_idx = 0u;
    g_cfg.ovp_mv = clamp_u16(g_cfg.ovp_mv, OVP_MIN_MV, OVP_MAX_MV);
    g_cfg.ocp_ma = clamp_u16(g_cfg.ocp_ma, OCP_MIN_MA, OCP_MAX_MA);
    g_cfg.opp_mw = clamp_u16(g_cfg.opp_mw, OPP_MIN_MW, OPP_MAX_MW);
    g_cfg.lvp_mv = clamp_u16(g_cfg.lvp_mv, LVP_MIN_MV, LVP_MAX_MV);
    if (g_cfg.set_ma > g_cfg.ocp_ma) g_cfg.set_ma = g_cfg.ocp_ma;

    for (i = 0; i < 3u; i++) {
        if (g_cfg.cur_pwm[i] == 0u || g_cfg.cur_pwm[i] > PWM_PERIOD_REG) {
            if (i == 0u) g_cfg.cur_pwm[0] = CUR_PWM_DEFAULT_100;
            else if (i == 1u) g_cfg.cur_pwm[1] = CUR_PWM_DEFAULT_1000;
            else g_cfg.cur_pwm[2] = CUR_PWM_DEFAULT_5000;
        }
    }
    if (g_cfg.v_scale_q16 < 200000UL || g_cfg.v_scale_q16 > 2000000UL) {
        g_cfg.v_scale_q16 = V_SCALE_DEFAULT;
    }
}

void settings_load(void)
{
    uint8_t i;
    uint8_t sum = 0;

    for (i = 0; i < CFG_IMAGE_LEN; i++) sum += g_flash[i];

    if (g_flash[0] != 0xA5u || g_flash[1] != 0x5Au ||
        g_flash[2] != CFG_VERSION || sum != g_flash[CFG_IMAGE_LEN]) {
        settings_defaults();
        return;
    }

    g_cfg.load_on     = (g_flash[3] & 0x01u);
    g_cfg.set_ma      = get16(4);
    g_cfg.step_idx    = g_flash[6];
    g_cfg.ovp_mv      = get16(7);
    g_cfg.ocp_ma      = get16(9);
    g_cfg.opp_mw      = get16(11);
    g_cfg.lvp_mv      = get16(13);
    g_cfg.cur_pwm[0]  = get16(15);
    g_cfg.cur_pwm[1]  = get16(17);
    g_cfg.cur_pwm[2]  = get16(19);
    g_cfg.v_scale_q16 = (uint32_t)g_flash[21] |
                        ((uint32_t)g_flash[22] << 8) |
                        ((uint32_t)g_flash[23] << 16) |
                        ((uint32_t)g_flash[24] << 24);
    settings_sanitize();
}

static void iap_trigger(void)
{
    TA = 0xAA; TA = 0x55;
    IAPTRG |= 0x01u;
}

void settings_save(void)
{
    uint8_t i;
    uint8_t sum = 0;
    uint8_t same = 1u;

    img[0] = 0xA5u;
    img[1] = 0x5Au;
    img[2] = CFG_VERSION;
    img[3] = g_cfg.load_on ? 0x01u : 0x00u;
    put16(&img[4], g_cfg.set_ma);
    img[6] = g_cfg.step_idx;
    put16(&img[7], g_cfg.ovp_mv);
    put16(&img[9], g_cfg.ocp_ma);
    put16(&img[11], g_cfg.opp_mw);
    put16(&img[13], g_cfg.lvp_mv);
    put16(&img[15], g_cfg.cur_pwm[0]);
    put16(&img[17], g_cfg.cur_pwm[1]);
    put16(&img[19], g_cfg.cur_pwm[2]);
    img[21] = (uint8_t)(g_cfg.v_scale_q16 & 0xFFu);
    img[22] = (uint8_t)((g_cfg.v_scale_q16 >> 8) & 0xFFu);
    img[23] = (uint8_t)((g_cfg.v_scale_q16 >> 16) & 0xFFu);
    img[24] = (uint8_t)((g_cfg.v_scale_q16 >> 24) & 0xFFu);
    for (i = 0; i < CFG_IMAGE_LEN; i++) sum += img[i];
    img[CFG_IMAGE_LEN] = sum;

    for (i = 0; i < CFG_TOTAL_LEN; i++) {
        if (g_flash[i] != img[i]) {
            same = 0;
            break;
        }
    }
    if (same) return;           /* avoid wearing flash when nothing changed */

    EA = 0;
    TA = 0xAA; TA = 0x55;
    SFRS = 0;

    TA = 0xAA; TA = 0x55;
    CHPCON |= 0x01u;            /* IAPEN */
    TA = 0xAA; TA = 0x55;
    IAPUEN |= 0x01u;            /* APUEN */

    IAPCN = 0x22u;              /* page erase */
    IAPAH = (uint8_t)(CFG_FLASH_ADDR >> 8);
    IAPAL = (uint8_t)(CFG_FLASH_ADDR & 0xFFu);
    IAPFD = 0xFFu;
    iap_trigger();

    IAPCN = 0x21u;              /* byte program */
    IAPAH = (uint8_t)(CFG_FLASH_ADDR >> 8);
    for (i = 0; i < CFG_TOTAL_LEN; i++) {
        IAPAL = (uint8_t)((CFG_FLASH_ADDR & 0xFFu) + i);
        IAPFD = img[i];
        iap_trigger();
    }

    TA = 0xAA; TA = 0x55;
    IAPUEN &= ~0x01u;           /* APUEN off */
    TA = 0xAA; TA = 0x55;
    CHPCON &= ~0x01u;           /* IAPEN off */

    EA = 1;
}

/* Piecewise linear mapping: set current (mA) -> PWM2 duty counts.
 * Calibration points: (0,0), (100,cur_pwm[0]), (1000,cur_pwm[1]), (5000,cur_pwm[2]);
 * above 5000 mA the last segment slope is extended. */
uint16_t settings_current_to_pwm(uint16_t ma)
{
    uint16_t m0, m1, p0, p1;
    int32_t num;
    int32_t pwm;

    if (ma < 100u) {
        m0 = 0u;   p0 = 0u;
        m1 = 100u; p1 = g_cfg.cur_pwm[0];
    } else if (ma < 1000u) {
        m0 = 100u;  p0 = g_cfg.cur_pwm[0];
        m1 = 1000u; p1 = g_cfg.cur_pwm[1];
    } else if (ma < 5000u) {
        m0 = 1000u; p0 = g_cfg.cur_pwm[1];
        m1 = 5000u; p1 = g_cfg.cur_pwm[2];
    } else if (ma == 5000u) {
        return g_cfg.cur_pwm[2];
    } else {
        m0 = 1000u; p0 = g_cfg.cur_pwm[1];
        m1 = 5000u; p1 = g_cfg.cur_pwm[2];
    }

    num = (int32_t)p1 - (int32_t)p0;
    pwm = (int32_t)p0 + ((((int32_t)ma - (int32_t)m0) * num) /
                         (int32_t)(m1 - m0));

    if (pwm < 0) pwm = 0;
    if (pwm > (int32_t)PWM_PERIOD_REG) pwm = (int32_t)PWM_PERIOD_REG;
    return (uint16_t)pwm;
}

/* Hardware OVP comparator threshold: DAC = PWM3 * VDD, load side = DAC * 11 */
uint16_t settings_ovp_to_dac(uint16_t ovp_mv)
{
    uint32_t duty = ((uint32_t)PWM_PERIOD * (uint32_t)ovp_mv) /
                    ((uint32_t)VADC_NOM_MV * (uint32_t)V_DIV_RATIO);
    if (duty > PWM_PERIOD_REG) duty = PWM_PERIOD_REG;
    return (uint16_t)duty;
}