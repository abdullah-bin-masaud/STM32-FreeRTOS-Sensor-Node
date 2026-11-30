#include "ringbuf.h"

bool ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint16_t capacity) {
    if (capacity < 2 || (capacity & (capacity - 1u)) != 0) return false;
    rb->buf = storage;
    rb->mask = (uint16_t)(capacity - 1u);
    rb->head = rb->tail = 0;
    rb->dropped = 0;
    return true;
}

bool ringbuf_put(ringbuf_t *rb, uint8_t byte) {
    uint16_t next = (uint16_t)((rb->head + 1u) & rb->mask);
    if (next == rb->tail) { rb->dropped++; return false; }
    rb->buf[rb->head] = byte;
    rb->head = next;
    return true;
}

bool ringbuf_get(ringbuf_t *rb, uint8_t *byte) {
    if (rb->tail == rb->head) return false;
    *byte = rb->buf[rb->tail];
    rb->tail = (uint16_t)((rb->tail + 1u) & rb->mask);
    return true;
}

uint16_t ringbuf_count(const ringbuf_t *rb) { return (uint16_t)((rb->head - rb->tail) & rb->mask); }
