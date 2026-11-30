#include "uart.h"

#include <stdarg.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "board.h"
#include "ringbuf.h"
#include "semphr.h"
#include "task.h"

static uint8_t rx_mem[256];
static ringbuf_t rx_rb;
static TaskHandle_t rx_task;
static SemaphoreHandle_t tx_mutex;

void uart_init(uint32_t baud) {
    ringbuf_init(&rx_rb, rx_mem, sizeof rx_mem);
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    (void)RCC->APB1ENR;
    /* PA2 = TX, PA3 = RX: alternate function 7 */
    GPIOA->MODER = (GPIOA->MODER & ~((3u << 4) | (3u << 6))) | (2u << 4) | (2u << 6);
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~((0xFu << 8) | (0xFu << 12))) | (7u << 8) | (7u << 12);
    USART2->BRR = (SystemCoreClock + baud / 2) / baud;   /* oversampling by 16 */
    USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE | USART_CR1_UE;
    NVIC_SetPriority(USART2_IRQn, 6);   /* must be >= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY */
    NVIC_EnableIRQ(USART2_IRQn);
    tx_mutex = xSemaphoreCreateMutex();
}

void uart_attach_rx_task(void *task_handle) { rx_task = (TaskHandle_t)task_handle; }

void USART2_IRQHandler(void) {
    BaseType_t woken = pdFALSE;
    uint32_t sr = USART2->SR;
    if (sr & (USART_SR_RXNE | USART_SR_ORE)) {
        uint8_t b = (uint8_t)USART2->DR;   /* reading DR also clears an overrun */
        ringbuf_put(&rx_rb, b);
        if (rx_task) vTaskNotifyGiveFromISR(rx_task, &woken);
    }
    portYIELD_FROM_ISR(woken);
}

int uart_read_byte(uint8_t *b) { return ringbuf_get(&rx_rb, b) ? 1 : 0; }

uint32_t uart_rx_dropped(void) { return rx_rb.dropped; }

static void tx_raw(const uint8_t *p, size_t len) {
    while (len--) {
        while (!(USART2->SR & USART_SR_TXE)) { }
        USART2->DR = *p++;
    }
    while (!(USART2->SR & USART_SR_TC)) { }
}

void uart_write(const void *data, size_t len) {
    int locked = (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) && tx_mutex;
    if (locked) xSemaphoreTake(tx_mutex, portMAX_DELAY);
    tx_raw((const uint8_t *)data, len);
    if (locked) xSemaphoreGive(tx_mutex);
}

void uart_printf(const char *fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) uart_write(buf, (size_t)(n < (int)sizeof buf ? n : (int)sizeof buf - 1));
}
