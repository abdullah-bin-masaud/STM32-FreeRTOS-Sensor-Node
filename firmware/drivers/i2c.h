#ifndef I2C_H
#define I2C_H
#include <stddef.h>
#include <stdint.h>

typedef enum { I2C_OK = 0, I2C_ERR_NACK, I2C_ERR_TIMEOUT, I2C_ERR_BUS } i2c_status_t;

/* I2C1 master, 100 kHz standard mode, blocking with timeouts (call from task context only).
 * A mutex serialises access so several tasks can share the bus. */
void i2c_init(void);
i2c_status_t i2c_write(uint8_t addr7, const uint8_t *data, size_t len);
i2c_status_t i2c_read(uint8_t addr7, uint8_t *data, size_t len);
/* write then read with a repeated START (register/command read) */
i2c_status_t i2c_write_read(uint8_t addr7, const uint8_t *wr, size_t wlen, uint8_t *rd, size_t rlen);
const char *i2c_status_name(i2c_status_t s);
#endif
