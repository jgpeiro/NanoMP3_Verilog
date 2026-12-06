#include "hw.h"
#include "uart.h"

void (*uart_idle_hook)(void);

void uart_putc(char c)
{
    while (((REG(UART_STATUS) >> 10) & 0x7F) == 0)
        if (uart_idle_hook) uart_idle_hook();
    REG(UART_DATA) = (uint8_t)c;
}
void uart_puts(const char *s)
{
    for (; *s; s++) {
        if (*s == '\n') uart_putc('\r');
        uart_putc(*s);
    }
}
int uart_getc(void)
{
    uint32_t v = REG(UART_DATA);
    return (v & 0x80000000u) ? -1 : (int)(v & 0xFF);
}
void uart_set_baud(uint32_t baud)
{
    while (((REG(UART_STATUS) >> 10) & 0x7F) != 64) ;      /* let the transmitter drain */
    for (volatile int i = 0; i < 2000; i++) ;
    REG(UART_DIV) = (CLK_HZ + baud / 2) / baud;
}
