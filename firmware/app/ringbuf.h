#ifndef RINGBUF_H
#define RINGBUF_H
#include <stdbool.h>
#include <stdint.h>

/* Single-producer / single-consumer byte ring buffer (lock-free: the ISR writes, a task reads).
 * Capacity must be a power of two; one slot is never used so full and empty can be told apart. */
typedef struct {
    uint8_t *buf;
    uint16_t mask;
    volatile uint16_t head;  /* written by producer */
    volatile uint16_t tail;  /* written by consumer */
    volatile uint32_t dropped;
} ringbuf_t;

bool ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint16_t capacity);
bool ringbuf_put(ringbuf_t *rb, uint8_t byte);   /* false (and dropped++) when full */
bool ringbuf_get(ringbuf_t *rb, uint8_t *byte);  /* false when empty */
uint16_t ringbuf_count(const ringbuf_t *rb);
#endif
