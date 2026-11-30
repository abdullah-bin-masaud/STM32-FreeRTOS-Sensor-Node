#ifndef TELEMETRY_H
#define TELEMETRY_H
#include <stddef.h>
#include <stdint.h>

/* Binary telemetry frame (little-endian), robust to line noise thanks to sync bytes + CRC-16:
 *   0xAA 0x55 | len (1) | type (1) | payload (len) | crc16 (2, over len..payload)
 * Type 0x01 sample payload (15 bytes): seq u16, temp_centi i16, rh_centi u16, temp_avg i16, alarm u8, uptime_ms u32,
 *                                      i2c_errors u16 */
#define TLM_SYNC0 0xAA
#define TLM_SYNC1 0x55
#define TLM_TYPE_SAMPLE 0x01
#define TLM_SAMPLE_LEN 15
#define TLM_MAX_FRAME (4 + 255 + 2)

typedef struct {
    uint16_t seq;
    int16_t temp_centi;
    uint16_t rh_centi;
    int16_t temp_avg_centi;
    uint8_t alarm;
    uint32_t uptime_ms;
    uint16_t i2c_errors;
} sample_t;

size_t tlm_encode_sample(const sample_t *s, uint8_t *out, size_t cap);

/* Streaming decoder: feed bytes one by one; returns 1 when a valid sample frame is complete. */
typedef struct {
    uint8_t buf[TLM_MAX_FRAME];
    size_t n;
    uint32_t crc_errors;
} tlm_decoder_t;

void tlm_decoder_init(tlm_decoder_t *d);
int tlm_decode_byte(tlm_decoder_t *d, uint8_t byte, sample_t *out);
#endif
