#include "fz35.h"

/* UART0: 115200 8N1 (Timer3 baud generator, SMOD=1, HIRC trimmed to 16.6 MHz)
 * P0.6 = TXD, P0.7 = RXD. Telemetry is printed here while LCD mapping is
 * still unknown. */
#define TXBUF_SIZE 256u
#define TXBUF_MASK (TXBUF_SIZE - 1u)

static uint8_t xdata txbuf[TXBUF_SIZE];
static uint8_t tx_head;
static uint8_t tx_tail;
static uint8_t tx_busy;

void uart_init(void)
{
    SCON = 0x50u;           /* mode 1, REN = 1 */
    PCON |= 0x80u;          /* SMOD = 1 */
    T3CON = 0x28u;          /* BRCK = 1 (Timer3 -> UART0), TR3 = 1, T3PS = 1/1 */
    RH3 = 0xFFu;
    RL3 = 0xF7u;            /* 16.6 MHz: 115278 bps (-0.07%) */
    ES = 1;
}

void uart_putc(uint8_t c)
{
    uint8_t next = (uint8_t)((tx_head + 1u) & TXBUF_MASK);

    if (next == tx_tail) return;        /* ring full: drop */
    txbuf[tx_head] = c;
    tx_head = next;

    if (!tx_busy) {
        tx_busy = 1u;
        SBUF = txbuf[tx_tail];
        tx_tail = (uint8_t)((tx_tail + 1u) & TXBUF_MASK);
    }
}

void uart_puts(char code *s)
{
    while (*s) {
        uart_putc((uint8_t)*s++);
    }
}

void uart_put_pad(uint32_t v, uint8_t width)
{
    uint8_t buf[10];
    uint8_t n = 0;

    do {
        buf[n++] = (uint8_t)('0' + (uint8_t)(v % 10u));
        v /= 10u;
    } while (v != 0u && n < 10u);
    while (n < width && n < 10u) {
        buf[n++] = (uint8_t)'0';
    }
    while (n != 0u) {
        uart_putc(buf[--n]);
    }
}

void uart_put_u32(uint32_t v)
{
    uart_put_pad(v, 1u);
}

void uart_put_mv(uint16_t mv)
{
    uart_put_u32(mv / 1000u);
    uart_putc('.');
    uart_put_pad((uint32_t)((mv % 1000u) / 10u), 2u);
}

void uart_put_ma(uint16_t ma)
{
    uart_put_u32(ma / 1000u);
    uart_putc('.');
    uart_put_pad((uint32_t)(ma % 1000u), 3u);
}

void uart_put_mw(uint32_t mw)
{
    uart_put_u32(mw / 1000u);
    uart_putc('.');
    uart_put_pad((mw % 1000u) / 10u, 2u);
}

void uart_put_deci(int16_t deci)
{
    uint16_t v;
    if (deci < 0) {
        uart_putc('-');
        v = (uint16_t)(-deci);
    } else {
        v = (uint16_t)deci;
    }
    uart_put_u32((uint32_t)(v / 10u));
    uart_putc('.');
    uart_put_pad((uint32_t)(v % 10u), 1u);
}

void uart_isr(void) interrupt 4
{
    if (RI) {
        RI = 0;                 /* RX unused for now */
    }
    if (TI) {
        TI = 0;
        if (tx_head != tx_tail) {
            SBUF = txbuf[tx_tail];
            tx_tail = (uint8_t)((tx_tail + 1u) & TXBUF_MASK);
        } else {
            tx_busy = 0;
        }
    }
}