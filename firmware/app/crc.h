#ifndef CRC_H
#define CRC_H
#include <stddef.h>
#include <stdint.h>

/* CRC-8 used by Si70xx / SHT sensors: polynomial 0x31 (x^8 + x^5 + x^4 + 1), init 0x00. */
uint8_t crc8_si70xx(const uint8_t *data, size_t len);
/* CRC-16/CCITT-FALSE: polynomial 0x1021, init 0xFFFF (telemetry frames). */
uint16_t crc16_ccitt(const uint8_t *data, size_t len);
#endif
