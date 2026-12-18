#include <intrins.h>
#include "fz35.h"

/* HT1621B LCD on P1.4 (DATA), P1.3 (WR), P1.2 (CS).
 * Segment map comes from segmap.csv (SEG0..SEG17 x COM0..COM3).
 * RAM model: lcd_ram[SEG], bit0..bit3 = COM0..COM3.
 * A dot is encoded as (SEG << 2) | COM, 0xFF = no such dot. */

#define DOT(seg, com)  ((uint8_t)(((seg) << 2) | (com)))
#define DOT_NONE       0xFFu

/* Working copy of HT1621 display RAM, flushed in one burst */
static uint8_t xdata lcd_ram[32];

/* Icon dots: order must match ICON_xxx enum in fz35.h */
static const uint8_t code icon_dots[] = {
    DOT(17, 0),   /* ICON_IN */
    DOT(17, 1),   /* ICON_OUT */
    DOT(17, 2),   /* ICON_SET */
    DOT(17, 3),   /* ICON_C   temperature */
    DOT(9, 3),    /* ICON_V */
    DOT(8, 0),    /* ICON_W */
    DOT(8, 1),    /* ICON_PCT */
    DOT(8, 3),    /* ICON_A */
    DOT(8, 2),    /* ICON_h */
    DOT(7, 3)     /* ICON_COLON */
};

/* Digit segment dots: [pos][a,b,c,d,e,f,g,dp], from segmap.csv.
 * pos0..pos3 = upper row left->right, pos4..pos7 = lower row left->right.
 * pos3 and pos7 have no dp (their COM3 dot is the V icon / colon). */
static const uint8_t code digit_dots[8][8] = {
    { 64, 60, 62, 67, 66, 65, 61, 63 },   /* pos0 */
    { 56, 52, 54, 59, 58, 57, 53, 55 },   /* pos1 */
    { 48, 44, 46, 51, 50, 49, 45, 47 },   /* pos2 */
    { 40, 36, 38, 43, 42, 41, 37, DOT_NONE }, /* pos3 */
    {  0,  4,  6,  3,  2,  1,  5,  7 },   /* pos4 */
    {  8, 12, 14, 11, 10,  9, 13, 15 },   /* pos5 */
    { 16, 20, 22, 19, 18, 17, 21, 23 },   /* pos6 */
    { 24, 28, 30, 27, 26, 25, 29, DOT_NONE }  /* pos7 */
};

/* 7-segment glyph bits: bit0=a .. bit6=g, bit7=dp */
static const uint8_t code font_digits[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

/* ---- HT1621 low level (WR half period ~ 24 nops, proven on this board) ---- */

static void lcd_dly(void)
{
    uint8_t i;
    for (i = 0; i < 24u; i++) {
        _nop_();
    }
}

static void lcd_wr_bit(uint8_t b)
{
    PIN_HT_DATA = b ? 1 : 0;
    PIN_HT_WR = 0;
    lcd_dly();
    PIN_HT_WR = 1;
    lcd_dly();
}

static void lcd_wr_msb(uint8_t v, uint8_t n)
{
    uint8_t i;
    for (i = 0; i < n; i++) {
        lcd_wr_bit((uint8_t)((v >> (n - 1u - i)) & 0x01u));
    }
}

static void lcd_wr_lsb(uint8_t v, uint8_t n)
{
    uint8_t i;
    for (i = 0; i < n; i++) {
        lcd_wr_bit((uint8_t)(v & 0x01u));
        v >>= 1;
    }
}

static void lcd_cmd(uint8_t cmd)
{
    PIN_HT_CS = 0;
    lcd_dly();
    lcd_wr_msb(0x04u, 3u);      /* 100 command mode */
    lcd_wr_msb(cmd, 8u);
    lcd_wr_bit(0);
    PIN_HT_CS = 1;
    lcd_dly();
}

void display_init(void)
{
    uint8_t i;

    P1M1 &= (uint8_t)~0x1Cu;    /* P1.2/P1.3/P1.4 push-pull */
    P1M2 |= 0x1Cu;

    PIN_HT_CS = 1;
    PIN_HT_WR = 1;
    PIN_HT_DATA = 1;
    for (i = 0; i < 200u; i++) lcd_dly();

    lcd_cmd(0x01u);             /* SYS EN */
    lcd_cmd(0x18u);             /* RC 256K */
    lcd_cmd(0x29u);             /* 1/3 bias, 4 COM */
    display_clear();
    display_flush();
    lcd_cmd(0x03u);             /* LCD ON */
}

void display_clear(void)
{
    uint8_t i;
    for (i = 0; i < 32u; i++) {
        lcd_ram[i] = 0x00u;
    }
}

void display_flush(void)
{
    uint8_t i;

    PIN_HT_CS = 0;
    lcd_dly();
    lcd_wr_msb(0x05u, 3u);      /* 101 write mode */
    lcd_wr_msb(0x00u, 6u);      /* start address 0 */
    for (i = 0; i < 32u; i++) {
        lcd_wr_lsb((uint8_t)(lcd_ram[i] & 0x0Fu), 4u);
        if ((i & 3u) == 3u) {
            inputs_encoder_poll(g_ms_now);   /* no missed encoder edges during flush */
        }
    }
    PIN_HT_CS = 1;
    lcd_dly();
}

/* ---- drawing primitives ---- */

static void set_dot(uint8_t dot, uint8_t on)
{
    uint8_t seg;
    uint8_t mask;

    if (dot == DOT_NONE) return;
    seg = (uint8_t)(dot >> 2);
    mask = (uint8_t)(1u << (dot & 3u));
    if (on) lcd_ram[seg] |= mask;
    else    lcd_ram[seg] &= (uint8_t)~mask;
}

void display_icon(uint8_t icon, uint8_t on)
{
    if (icon >= (uint8_t)(sizeof(icon_dots) / sizeof(icon_dots[0]))) return;
    set_dot(icon_dots[icon], on);
}

static void draw_glyph(uint8_t pos, uint8_t glyph)
{
    uint8_t i;
    uint8_t dot;

    for (i = 0; i < 8u; i++) {
        if (glyph & (uint8_t)(1u << i)) {
            dot = digit_dots[pos][i];
            if (dot != DOT_NONE) lcd_ram[dot >> 2] |= (uint8_t)(1u << (dot & 3u));
        }
    }
}

static uint8_t glyph_of(char c)
{
    if (c >= '0' && c <= '9') return font_digits[(uint8_t)(c - '0')];
    switch (c) {
    case 'F': return 0x71u;     /* a e f g */
    case 'P': return 0x73u;     /* a b e f g */
    case 'C': return 0x39u;     /* a d e f */
    case 'L': return 0x38u;     /* d e f */
    case 'U': return 0x3Eu;     /* b c d e f */
    case 'V': return 0x3Eu;     /* approximated by U */
    case 'O': return 0x3Fu;     /* same as 0 */
    case 'T':
    case 't': return 0x78u;     /* d e f g */
    case 'A': return 0x77u;     /* a b c e f g */
    case '-': return 0x40u;     /* g */
    default:  return 0x00u;
    }
}

/* Draw 4-digit row text, left aligned. Supports 0-9, F, P, C, L, U/V, O, t, A, '-' */
void display_text(uint8_t row, char code *s)
{
    uint8_t pos = row ? 4u : 0u;
    uint8_t i;
    char c;

    for (i = 0; i < 4u; i++) {
        c = *s;
        if (c != 0) s++;
        draw_glyph((uint8_t)(pos + i), glyph_of(c));
    }
}

/* Fixed-point number in `width` consecutive digit positions:
 * v is the integer value in units of 10^-decimals (e.g. 12.34V -> v=1234, decimals=2).
 * Leading zeros are blanked except one digit before the decimal point. */
static void draw_number(uint8_t pos, uint8_t width, uint16_t v, uint8_t decimals)
{
    uint8_t digits[4];
    uint8_t i;
    uint8_t int_digits;
    uint8_t blankable;
    int8_t dp_idx;
    uint8_t started = 0;
    uint16_t tmp = v;
    uint16_t maxv = (width == 4u) ? 9999u : 999u;

    if (tmp > maxv) tmp = maxv;
    for (i = width; i > 0u; i--) {
        digits[i - 1u] = (uint8_t)(tmp % 10u);
        tmp /= 10u;
    }

    int_digits = (width > decimals) ? (uint8_t)(width - decimals) : 1u;
    blankable = (uint8_t)(int_digits - 1u);
    dp_idx = (decimals == 0u) ? -1 : (int8_t)(width - 1u - decimals);

    for (i = 0; i < width; i++) {
        uint8_t glyph = 0;
        if (digits[i] != 0u) started = 1u;
        if (started || i >= blankable) {
            glyph = font_digits[digits[i]];
        }
        if (dp_idx >= 0 && i == (uint8_t)dp_idx) glyph |= 0x80u;
        draw_glyph((uint8_t)(pos + i), glyph);
    }
}

void display_num(uint8_t row, uint16_t v, uint8_t decimals)
{
    draw_number(row ? 4u : 0u, 4u, v, decimals);
}

/* Temperature on the upper row in 0.1 C, e.g. " 25.3" or "-5.2" */
void display_temp(int16_t deci)
{
    uint16_t v;

    if (deci < 0) {
        v = (uint16_t)(-deci);
        if (v > 200u) v = 200u;
        draw_glyph(0u, 0x40u);          /* '-' */
        if (v >= 100u) {                /* -10.0 .. -20.0 */
            draw_glyph(1u, font_digits[v / 100u]);
            draw_glyph(2u, (uint8_t)(font_digits[(v / 10u) % 10u] | 0x80u));
            draw_glyph(3u, font_digits[v % 10u]);
        } else if (v >= 10u) {          /* -1.0 .. -9.9 */
            draw_glyph(1u, (uint8_t)(font_digits[v / 10u] | 0x80u));
            draw_glyph(2u, font_digits[v % 10u]);
        } else {                        /* -0.1 .. -0.9 */
            draw_glyph(1u, (uint8_t)(font_digits[0] | 0x80u));
            draw_glyph(2u, font_digits[v]);
        }
    } else {
        v = (uint16_t)deci;
        if (v > 999u) v = 999u;
        draw_number(0u, 4u, v, 1u);
    }
}