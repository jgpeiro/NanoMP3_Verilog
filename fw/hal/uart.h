#pragma once
#include <stdint.h>
void uart_putc(char c);
void uart_puts(const char *s);
int uart_getc(void);              /* -1 when the receive FIFO is empty */
void uart_set_baud(uint32_t baud);
extern void (*uart_idle_hook)(void);   /* called while waiting for room in the TX FIFO */
