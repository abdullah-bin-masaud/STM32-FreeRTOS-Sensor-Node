#ifndef UART_H
#define UART_H
#include <stddef.h>
#include <stdint.h>

/* USART2 driver: interrupt-driven receive into a lock-free ring buffer (the CLI task is notified per byte),
 * mutex-protected blocking transmit so several tasks can print without mixing their lines. */
void uart_init(uint32_t baud);
void uart_attach_rx_task(void *task_handle);
int uart_read_byte(uint8_t *b);                 /* 1 = got a byte, 0 = empty */
void uart_write(const void *data, size_t len);  /* thread-safe once the scheduler runs */
void uart_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint32_t uart_rx_dropped(void);
#endif
