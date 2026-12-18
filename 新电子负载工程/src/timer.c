#include "board.h"

/* Timer0: 1 ms system tick @ 16.6 MHz, Fsys clock source.
 * Reload = 65536 - 16600 = 48936 = 0xBF28. */
volatile uint8_t g_tick_1ms;

void timer0_init(void)
{
    CKCON |= 0x08u;                     /* T0M = 1: Timer0 counts Fsys */
    TMOD = (TMOD & 0xF0u) | 0x01u;      /* Timer0 mode 1, 16-bit */
    TH0 = 0xBFu;
    TL0 = 0x28u;
    TF0 = 0;
    ET0 = 1;
    TR0 = 1;
}

void timer0_isr(void) interrupt 1
{
    TH0 = 0xBFu;
    TL0 = 0x28u;
    g_tick_1ms = 1;
}