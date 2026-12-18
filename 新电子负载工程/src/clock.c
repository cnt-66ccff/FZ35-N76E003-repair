#include "board.h"

sfr RCTRIM0 = 0x84;
sfr RCTRIM1 = 0x85;

/* Trim HIRC 16 MHz -> 16.6 MHz once after power-on (N76E003 datasheet 13.5).
 * 16.6 MHz lets Timer3 clock UART0 at 115200 baud with -0.07% error. */
void clock_init(void)
{
    CKDIV = 0;

    if ((PCON & 0x10u) != 0u) {
        uint8_t hirc0 = RCTRIM0;
        uint8_t hirc1 = RCTRIM1;
        uint16_t trim = ((uint16_t)hirc0 << 1) + (hirc1 & 0x01u);

        trim -= 15u;
        hirc1 = (uint8_t)(trim & 0x01u);
        hirc0 = (uint8_t)(trim >> 1);

        TA = 0xAA; TA = 0x55;
        RCTRIM0 = hirc0;
        TA = 0xAA; TA = 0x55;
        RCTRIM1 = hirc1;

        PCON &= ~0x10u;   /* clear power-on flag: trim stays latched */
    }
}