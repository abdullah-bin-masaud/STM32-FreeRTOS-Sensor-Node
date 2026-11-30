#include "si7021.h"

#include "FreeRTOS.h"
#include "crc.h"
#include "sensor_math.h"
#include "task.h"

#define CMD_MEASURE_RH_HOLD   0xE5  /* hold master: the sensor stretches SCL until the result is ready */
#define CMD_MEASURE_T_HOLD    0xE3
#define CMD_READ_T_FROM_RH    0xE0  /* temperature measured during the last RH conversion (no CRC) */
#define CMD_RESET             0xFE

static i2c_status_t last_err;
static uint8_t last_raw[3];

const uint8_t *si7021_last_raw(void) { return last_raw; }

i2c_status_t si7021_last_i2c_error(void) { return last_err; }

static si7021_status_t read_word(uint8_t cmd, uint16_t *code, int with_crc) {
    uint8_t rx[3];
    last_err = i2c_write_read(SI7021_ADDR, &cmd, 1, rx, with_crc ? 3 : 2);
    if (last_err != I2C_OK) return SI7021_ERR_I2C;
    last_raw[0] = rx[0]; last_raw[1] = rx[1]; last_raw[2] = with_crc ? rx[2] : 0;
#ifndef SI7021_SKIP_CRC
    if (with_crc && crc8_si70xx(rx, 2) != rx[2]) return SI7021_ERR_CRC;
#else
    /* SIM=1 build only: Renode's Si70xx model sends 0x00 in place of the checksum. Real sensors are always checked. */
    (void)with_crc;
#endif
    *code = (uint16_t)((rx[0] << 8) | rx[1]);
    return SI7021_OK;
}

si7021_status_t si7021_reset(void) {
    uint8_t cmd = CMD_RESET;
    if (i2c_write(SI7021_ADDR, &cmd, 1) != I2C_OK) return SI7021_ERR_I2C;
    vTaskDelay(pdMS_TO_TICKS(20));   /* power-up time after reset: 15 ms max */
    return SI7021_OK;
}

si7021_status_t si7021_measure(int32_t *temp_centi, int32_t *rh_centi) {
    uint16_t rh_code, t_code;
    si7021_status_t s = read_word(CMD_MEASURE_RH_HOLD, &rh_code, 1);
    if (s != SI7021_OK) return s;
    s = read_word(CMD_MEASURE_T_HOLD, &t_code, 1);
    if (s != SI7021_OK) return s;
    *rh_centi = si7021_rh_centi(rh_code);
    *temp_centi = si7021_temp_centi(t_code);
    return SI7021_OK;
}
