#include "telemetry.h"

#include <string.h>

#include "crc.h"

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t *p) { return get16(p) | ((uint32_t)get16(p + 2) << 16); }

size_t tlm_encode_sample(const sample_t *s, uint8_t *out, size_t cap) {
    const size_t total = 4 + TLM_SAMPLE_LEN + 2;
    if (cap < total) return 0;
    out[0] = TLM_SYNC0; out[1] = TLM_SYNC1; out[2] = TLM_SAMPLE_LEN; out[3] = TLM_TYPE_SAMPLE;
    uint8_t *p = out + 4;
    put16(p, s->seq); put16(p + 2, (uint16_t)s->temp_centi); put16(p + 4, s->rh_centi);
    put16(p + 6, (uint16_t)s->temp_avg_centi); p[8] = s->alarm; put32(p + 9, s->uptime_ms); put16(p + 13, s->i2c_errors);
    put16(out + 4 + TLM_SAMPLE_LEN, crc16_ccitt(out + 2, 2 + TLM_SAMPLE_LEN));
    return total;
}

void tlm_decoder_init(tlm_decoder_t *d) { d->n = 0; d->crc_errors = 0; }

int tlm_decode_byte(tlm_decoder_t *d, uint8_t b, sample_t *out) {
    if (d->n == 0 && b != TLM_SYNC0) return 0;
    if (d->n == 1 && b != TLM_SYNC1) { d->n = (b == TLM_SYNC0) ? 1 : 0; return 0; }
    d->buf[d->n++] = b;
    if (d->n < 4) return 0;
    size_t len = d->buf[2], total = 4 + len + 2;
    if (d->n < total) return 0;
    d->n = 0;
    uint16_t crc = get16(d->buf + 4 + len);
    if (crc != crc16_ccitt(d->buf + 2, 2 + len)) { d->crc_errors++; return 0; }
    if (d->buf[3] != TLM_TYPE_SAMPLE || len != TLM_SAMPLE_LEN) return 0;
    const uint8_t *p = d->buf + 4;
    out->seq = get16(p); out->temp_centi = (int16_t)get16(p + 2); out->rh_centi = get16(p + 4);
    out->temp_avg_centi = (int16_t)get16(p + 6); out->alarm = p[8]; out->uptime_ms = get32(p + 9);
    out->i2c_errors = get16(p + 13);
    return 1;
}
