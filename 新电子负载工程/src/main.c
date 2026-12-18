#include "fz35.h"

enum {
    MENU_F0 = 0, MENU_F1, MENU_F2, MENU_F3, MENU_F4,
    MENU_C1, MENU_C2, MENU_C3, MENU_C4, MENU_COUNT
};

enum {
    TRIP_NONE = 0, TRIP_OVP, TRIP_OPP, TRIP_LVP, TRIP_OTP
};

static const uint16_t code step_ma_tbl[3] = { 1u, 10u, 100u };
static const uint16_t code cal_targets_ma[3] = { 100u, 1000u, 5000u };

static uint8_t  mode_menu;
static uint8_t  menu_idx;
static uint8_t  load_on;        /* actual output state */
static uint8_t  trip;           /* latched protection cause */
static uint16_t active_ma;      /* current applied to the output */
static uint16_t active_pwm;     /* PWM2 duty currently applied */
static uint16_t meas_mv;
static uint32_t meas_mw;
static int16_t  meas_temp;
static uint8_t  need_print;
uint32_t g_ms_now;
static uint32_t last_print_ms;
static uint32_t trip_ms;     /* moment the last protection trip happened */

/* ---------------- watchdog ---------------- */

static void wdt_init(void)
{
    TA = 0xAA; TA = 0x55;
    WDCON = 0x97u;      /* WDTR=1 run, WIDPD=1, WDPS=111 (~1.64 s), flags cleared */
}

static void wdt_feed(void)
{
    EA = 0;
    TA = 0xAA; TA = 0x55;
    WDCON |= 0x40u;     /* WDCLR */
    EA = 1;
}

/* ---------------- output control ---------------- */

static void output_apply(void)
{
    if (load_on) {
        active_pwm = settings_current_to_pwm(active_ma);
        pwm_set_load(active_pwm);
        pwm_fan(1);
    } else {
        active_pwm = 0;
        pwm_set_load(0);
        pwm_fan(0);
    }
}

static void update_ovp_dac(void)
{
    pwm_set_ovp_dac(settings_ovp_to_dac(g_cfg.ovp_mv));
}

/* ---------------- reporting over UART ---------------- */

static void print_trip_name(uint8_t t)
{
    switch (t) {
    case TRIP_OVP: uart_puts("OVP"); break;
    case TRIP_OPP: uart_puts("OPP"); break;
    case TRIP_LVP: uart_puts("LVP"); break;
    case TRIP_OTP: uart_puts("OTP"); break;
    default:       uart_puts("NONE"); break;
    }
}

static void print_menu_line(void)
{
    switch (menu_idx) {
    case MENU_F0:
        uart_puts("MENU F-0 STEP="); uart_put_ma(step_ma_tbl[g_cfg.step_idx]);
        uart_puts("A\r\n"); break;
    case MENU_F1:
        uart_puts("MENU F-1 OVP="); uart_put_mv(g_cfg.ovp_mv);
        uart_puts("V\r\n"); break;
    case MENU_F2:
        uart_puts("MENU F-2 OCP="); uart_put_ma(g_cfg.ocp_ma);
        uart_puts("A\r\n"); break;
    case MENU_F3:
        uart_puts("MENU F-3 OPP="); uart_put_mw(g_cfg.opp_mw);
        uart_puts("W\r\n"); break;
    case MENU_F4:
        uart_puts("MENU F-4 LVP="); uart_put_mv(g_cfg.lvp_mv);
        uart_puts("V\r\n"); break;
    case MENU_C1:
        uart_puts("MENU C-1 CAL-V: apply 10.00V, press KEY\r\n"); break;
    case MENU_C2:
        uart_puts("MENU C-2 CAL-I 0.100A PWM="); uart_put_u32(g_cfg.cur_pwm[0]);
        uart_puts("\r\n"); break;
    case MENU_C3:
        uart_puts("MENU C-3 CAL-I 1.000A PWM="); uart_put_u32(g_cfg.cur_pwm[1]);
        uart_puts("\r\n"); break;
    case MENU_C4:
        uart_puts("MENU C-4 CAL-I 5.000A PWM="); uart_put_u32(g_cfg.cur_pwm[2]);
        uart_puts("\r\n"); break;
    default: break;
    }
}

static void print_cfg_line(void)
{
    uart_puts("CFG STEP="); uart_put_ma(step_ma_tbl[g_cfg.step_idx]); uart_puts("A ");
    uart_puts("OVP="); uart_put_mv(g_cfg.ovp_mv); uart_puts("V ");
    uart_puts("OCP="); uart_put_ma(g_cfg.ocp_ma); uart_puts("A ");
    uart_puts("OPP="); uart_put_mw(g_cfg.opp_mw); uart_puts("W ");
    uart_puts("LVP="); uart_put_mv(g_cfg.lvp_mv); uart_puts("V\r\n");
}

static void print_report(void)
{
    uart_puts(load_on ? "ON  " : "OFF ");
    uart_puts("V="); uart_put_mv(meas_mv); uart_puts("V ");
    uart_puts("OUT="); uart_put_ma(load_on ? active_ma : 0u); uart_puts("A ");
    uart_puts("SET="); uart_put_ma(g_cfg.set_ma); uart_puts("A ");
    uart_puts("P="); uart_put_mw(meas_mw); uart_puts("W ");
    uart_puts("T="); uart_put_deci(meas_temp); uart_puts("C ");
    uart_puts("FAN="); uart_putc(load_on ? '1' : '0'); uart_putc(' ');
    uart_puts("TRIP="); print_trip_name(trip);
    uart_puts("\r\n");

    if (mode_menu) print_menu_line();
    else           print_cfg_line();
}


/* ---------------- LCD rendering ---------------- */

static void refresh_display(void)
{
    uint8_t blink_on;
    uint8_t show_temp;
    uint8_t k;

    display_clear();

    if (trip != TRIP_NONE && !mode_menu &&
        (uint32_t)(g_ms_now - trip_ms) < 2000UL) {
        /* trip: blink fault code on upper row for 2 s, 500 ms on / off */
        blink_on = ((((uint32_t)(g_ms_now / 500UL)) & 1UL) == 0UL);
        if (blink_on) {
            switch (trip) {
            case TRIP_OVP: display_text(0u, "0UP"); break;
            case TRIP_OPP: display_text(0u, "0PP"); break;
            case TRIP_LVP: display_text(0u, "LUP"); break;
            case TRIP_OTP: display_text(0u, "0tP"); break;
            default: break;
            }
        }
        display_flush();
        return;
    }

    if (!mode_menu) {
        /* upper row: voltage (IN+V), 1 s out of every 6 s shows temperature */
        show_temp = (((g_ms_now % 6000UL) >= 5000UL) ? 1u : 0u);
        display_icon(ICON_IN, 1u);
        if (show_temp) {
            display_icon(ICON_C, 1u);
            display_temp(meas_temp);
        } else {
            display_icon(ICON_V, 1u);
            display_num(0u, (uint16_t)(meas_mv / 10u), 2u);
        }
        /* lower row: actual output current (OUT+A) or set value (SET+A) */
        display_icon(ICON_A, 1u);
        if (load_on && g_cfg.set_ma == active_ma) {
            display_icon(ICON_OUT, 1u);
            display_num(1u, active_ma, 3u);
        } else {
            display_icon(ICON_SET, 1u);
            display_num(1u, g_cfg.set_ma, 3u);
        }
        display_flush();
        return;
    }

    /* menu / calibration pages */
    display_icon(ICON_SET, 1u);
    switch (menu_idx) {
    case MENU_F0:
        display_text(0u, "F-0");
        display_icon(ICON_A, 1u);
        display_num(1u, step_ma_tbl[g_cfg.step_idx], 3u);
        break;
    case MENU_F1:
        display_text(1u, "F-1");
        display_icon(ICON_V, 1u);
        display_num(0u, (uint16_t)(g_cfg.ovp_mv / 10u), 2u);
        break;
    case MENU_F2:
        display_text(0u, "F-2");
        display_icon(ICON_A, 1u);
        display_num(1u, g_cfg.ocp_ma, 3u);
        break;
    case MENU_F3:
        display_text(0u, "F-3");
        display_icon(ICON_W, 1u);
        display_num(1u, (uint16_t)(g_cfg.opp_mw / 10u), 2u);
        break;
    case MENU_F4:
        display_text(1u, "F-4");
        display_icon(ICON_V, 1u);
        display_num(0u, (uint16_t)(g_cfg.lvp_mv / 10u), 2u);
        break;
    case MENU_C1:
        display_text(1u, "C-1");
        display_icon(ICON_V, 1u);
        display_num(0u, (uint16_t)(meas_mv / 10u), 2u);
        break;
    case MENU_C2:
    case MENU_C3:
    case MENU_C4:
        k = (uint8_t)(menu_idx - MENU_C2);
        if (menu_idx == MENU_C2)      display_text(0u, "C-2");
        else if (menu_idx == MENU_C3) display_text(0u, "C-3");
        else                          display_text(0u, "C-4");
        display_icon(ICON_A, 1u);
        display_icon(ICON_OUT, load_on);
        display_num(1u, cal_targets_ma[k], 3u);
        break;
    default: break;
    }
    display_flush();
}

/* ---------------- protections ---------------- */

static void trip_now(uint8_t cause)
{
    trip = cause;
    trip_ms = g_ms_now;
    load_on = 0;
    g_cfg.load_on = 0;
    output_apply();
    settings_save();

    uart_puts("!TRIP "); print_trip_name(cause);
    uart_puts(" V="); uart_put_mv(meas_mv); uart_puts("V");
    uart_puts(" T="); uart_put_deci(meas_temp); uart_puts("C\r\n");

    print_report();
    last_print_ms = g_ms_now;
    need_print = 0;
    refresh_display();
}

static void sample_and_protect(void)
{
    uint16_t adc_v = adc_read_avg(ADC_CH_VOLT, 8u);
    uint16_t adc_n = adc_read_avg(ADC_CH_NTC, 8u);

    meas_mv = (uint16_t)(((uint32_t)adc_v * g_cfg.v_scale_q16) >> 16);
    meas_temp = ntc_adc_to_deciC(adc_n);
    meas_mw = load_on ? (((uint32_t)active_ma * (uint32_t)meas_mv) / 1000UL) : 0UL;

    if (!load_on) return;
    if (mode_menu && menu_idx >= MENU_C1) return;  /* calibration service mode */

    if (meas_mv > g_cfg.ovp_mv) {
        trip_now(TRIP_OVP);
    } else if (meas_temp > 800) {                  /* OTP: 80.0 C, fixed */
        trip_now(TRIP_OTP);
    } else if (meas_mw > (uint32_t)g_cfg.opp_mw) {
        trip_now(TRIP_OPP);
    } else if (meas_mv < g_cfg.lvp_mv) {
        trip_now(TRIP_LVP);
    }
}

/* ---------------- menu helpers ---------------- */

static uint16_t clamp_add_u16(uint16_t cur, int32_t delta, uint16_t lo, uint16_t hi)
{
    int32_t v = (int32_t)cur + delta;
    if (v < (int32_t)lo) v = (int32_t)lo;
    if (v > (int32_t)hi) v = (int32_t)hi;
    return (uint16_t)v;
}

static void menu_goto(uint8_t new_idx, uint8_t old_idx)
{
    /* Leaving a calibration item turns the load off (wrap C-4 -> F-0) */
    if (new_idx <= MENU_F4 && old_idx >= MENU_C1) {
        load_on = 0;
        trip = TRIP_NONE;
        output_apply();
    }

    menu_idx = new_idx;

    if (new_idx == MENU_C1) {
        if (load_on) {
            load_on = 0;
            trip = TRIP_NONE;
            output_apply();
        }
    } else if (new_idx >= MENU_C2) {
        uint8_t k = (uint8_t)(new_idx - MENU_C2);
        /* Enter calibration with output OFF; KEY switches the test current on */
        load_on = 0;
        trip = TRIP_NONE;
        active_ma = cal_targets_ma[k];
        active_pwm = 0;
        output_apply();
    } else if (new_idx == MENU_F0) {
        /* F items keep the previous output state; nothing to do */
    }
    need_print = 1;
}

static void calibrate_voltage(void)
{
    uint16_t adc = adc_read_avg(ADC_CH_VOLT, 64u);

    if (adc < 64u || adc > 4050u) {
        uart_puts("CAL-V FAIL: ADC out of range\r\n");
        return;
    }
    g_cfg.v_scale_q16 = (10000UL * 65536UL) / (uint32_t)adc;
    meas_mv = (uint16_t)(((uint32_t)adc * g_cfg.v_scale_q16) >> 16);

    uart_puts("CAL-V OK: V="); uart_put_mv(meas_mv);
    uart_puts("V scale="); uart_put_u32(g_cfg.v_scale_q16);
    uart_puts("\r\n");
    need_print = 1;
}

/* ---------------- event handlers ---------------- */

static void handle_encoder(int8_t steps, uint8_t fast)
{
    int32_t delta = (int32_t)steps;

    if (!mode_menu) {
        int32_t step = (int32_t)step_ma_tbl[g_cfg.step_idx];
        int32_t v;
        if (fast) step *= 10;       /* fast rotation = x10 step */
        v = (int32_t)g_cfg.set_ma + delta * step;
        if (v < 0) v = 0;
        if (v > (int32_t)g_cfg.ocp_ma) v = (int32_t)g_cfg.ocp_ma;
        g_cfg.set_ma = (uint16_t)v;
        return;
    }

    switch (menu_idx) {
    case MENU_F0: {
        int idx = (int)g_cfg.step_idx + (int)delta;
        idx %= 3;
        if (idx < 0) idx += 3;
        g_cfg.step_idx = (uint8_t)idx;
        break;
    }
    case MENU_F1: {
        int32_t d = delta * (fast ? 1000L : 100L);
        g_cfg.ovp_mv = clamp_add_u16(g_cfg.ovp_mv, d, OVP_MIN_MV, OVP_MAX_MV);
        update_ovp_dac();
        break;
    }
    case MENU_F2: {
        int32_t d = delta * (fast ? 1000L : 100L);
        g_cfg.ocp_ma = clamp_add_u16(g_cfg.ocp_ma, d, OCP_MIN_MA, OCP_MAX_MA);
        if (g_cfg.set_ma > g_cfg.ocp_ma) g_cfg.set_ma = g_cfg.ocp_ma;
        break;
    }
    case MENU_F3: {
        int32_t d = delta * (fast ? 1000L : 100L);
        g_cfg.opp_mw = clamp_add_u16(g_cfg.opp_mw, d, OPP_MIN_MW, OPP_MAX_MW);
        break;
    }
    case MENU_F4: {
        int32_t d = delta * (fast ? 1000L : 100L);
        g_cfg.lvp_mv = clamp_add_u16(g_cfg.lvp_mv, d, LVP_MIN_MV, LVP_MAX_MV);
        break;
    }
    case MENU_C2:
    case MENU_C3:
    case MENU_C4: {
        uint8_t k = (uint8_t)(menu_idx - MENU_C2);
        int32_t step = fast ? 10L : 1L;
        int32_t v = (int32_t)g_cfg.cur_pwm[k] + delta * step;
        if (v < 1L) v = 1L;
        if (v > (int32_t)PWM_PERIOD_REG) v = (int32_t)PWM_PERIOD_REG;
        g_cfg.cur_pwm[k] = (uint16_t)v;
        if (load_on) {
            active_pwm = (uint16_t)v;
            pwm_set_load(active_pwm);
        }
        break;
    }
    default:
        break;
    }
}

static void handle_key_click(void)
{
    if (!mode_menu) {
        if (load_on) {
            load_on = 0;
            g_cfg.load_on = 0;
            trip = TRIP_NONE;
            output_apply();
        } else {
            load_on = 1;
            trip = TRIP_NONE;
            active_ma = g_cfg.set_ma;
            output_apply();
            g_cfg.load_on = 1;
        }
        settings_save();
    } else if (menu_idx == MENU_C1) {
        calibrate_voltage();
    } else if (menu_idx >= MENU_C2) {
        uint8_t k = (uint8_t)(menu_idx - MENU_C2);
        if (load_on) {
            load_on = 0;
            active_pwm = 0;
            pwm_set_load(0);
            pwm_fan(0);
        } else {
            load_on = 1;
            active_ma = cal_targets_ma[k];
            active_pwm = g_cfg.cur_pwm[k];
            pwm_set_load(active_pwm);
            pwm_fan(1);
        }
    }
}

static void handle_enc_click(void)
{
    if (!mode_menu) {
        active_ma = g_cfg.set_ma;
        if (load_on) output_apply();
        settings_save();
    } else {
        uint8_t old = menu_idx;
        uint8_t next = (uint8_t)(old + 1u);
        if (next >= MENU_COUNT) next = MENU_F0;
        menu_goto(next, old);
    }
}

static void handle_enc_long(void)
{
    if (!mode_menu) {
        mode_menu = 1;
        menu_idx = MENU_F0;
        uart_puts("ENTER MENU: turn=adjust press=next hold2s=save&exit\r\n");
    } else {
        uart_puts("MENU SAVE & EXIT\r\n");
        mode_menu = 0;
        load_on = 0;
        trip = TRIP_NONE;
        output_apply();
        g_cfg.load_on = 0;
        active_ma = g_cfg.set_ma;
        menu_idx = MENU_F0;
        settings_save();
    }
    need_print = 1;
}

/* ---------------- main ---------------- */

static void gpio_init(void)
{
    P0 = 0xFF; P1 = 0xFF; P3 = 0xFF;
    P0M1 = 0x00; P0M2 = 0x00;
    P1M1 = 0x00; P1M2 = 0x00;
    P3M1 = 0x00; P3M2 = 0x00;
}

void main(void)
{
    uint32_t last_adc_ms = 0;
    uint32_t last_disp_ms = 0;
    int8_t steps;
    uint8_t fast;

    gpio_init();
    clock_init();
    wdt_init();
    pwm_init();
    adc_init();
    inputs_init();
    display_init();
    uart_init();
    settings_load();
    timer0_init();
    EA = 1;

    active_ma = g_cfg.set_ma;
    load_on = g_cfg.load_on;
    trip = TRIP_NONE;
    mode_menu = 0;
    menu_idx = MENU_F0;
    need_print = 0;
    g_ms_now = 0;

    update_ovp_dac();
    output_apply();

    uart_puts("\r\nFZ35 e-load start (N76E003) UART 115200 8N1\r\n");
    print_report();
    last_print_ms = g_ms_now;

    while (1) {
        wdt_feed();
        inputs_encoder_poll(g_ms_now);

        if (!g_tick_1ms) continue;
        g_tick_1ms = 0;
        g_ms_now++;
        inputs_1ms(g_ms_now);

        if (inputs_take_encoder(&steps, &fast)) {
            handle_encoder(steps, fast);
            need_print = 1;
        }
        if (inputs_take_key_click()) {
            handle_key_click();
            need_print = 1;
        }
        if (inputs_take_enc_click()) {
            handle_enc_click();
            need_print = 1;
        }
        if (inputs_take_enc_long()) {
            handle_enc_long();
            need_print = 1;
        }

        if ((uint32_t)(g_ms_now - last_adc_ms) >= 10u) {
            last_adc_ms = g_ms_now;
            sample_and_protect();
        }

        if ((uint32_t)(g_ms_now - last_disp_ms) >= 100u) {
            last_disp_ms = g_ms_now;
            refresh_display();
        }

        if ((need_print && (uint32_t)(g_ms_now - last_print_ms) >= 20u) ||
            (uint32_t)(g_ms_now - last_print_ms) >= 200u) {
            print_report();
            last_print_ms = g_ms_now;
            need_print = 0;
        }
    }
}