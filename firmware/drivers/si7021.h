#ifndef SI7021_H
#define SI7021_H
#include <stdint.h>

#include "i2c.h"

#define SI7021_ADDR 0x40

typedef enum { SI7021_OK = 0, SI7021_ERR_I2C, SI7021_ERR_CRC } si7021_status_t;

/* Measure relative humidity (0xE5) and temperature (0xE3), hold-master mode; both results are checked with
 * the sensor's CRC-8 so a corrupted read is rejected instead of reported. Values in hundredths (2345 = 23.45). */
si7021_status_t si7021_measure(int32_t *temp_centi, int32_t *rh_centi);
si7021_status_t si7021_reset(void);
i2c_status_t si7021_last_i2c_error(void);
const uint8_t *si7021_last_raw(void);      /* bytes of the last read: MSB, LSB, CRC */  /* detail of the last SI7021_ERR_I2C */
#endif
