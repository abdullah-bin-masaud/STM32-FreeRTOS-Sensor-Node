#ifndef SENSOR_MATH_H
#define SENSOR_MATH_H
#include <stdint.h>

/* Si7021 datasheet conversions in fixed point (no floating point needed on the MCU).
 * Results are in hundredths: 2345 = 23.45 degC, 4512 = 45.12 %RH. */
int32_t si7021_temp_centi(uint16_t code);
int32_t si7021_rh_centi(uint16_t code);   /* clamped to 0..10000 as the datasheet recommends */

/* Moving average of the last N samples with median-of-3 spike rejection. */
#define FILTER_N 8
typedef struct {
    int32_t win[FILTER_N];
    int32_t last3[3];
    uint8_t count, idx, n3, i3;
    int64_t sum;
} filter_t;

void filter_init(filter_t *f);
int32_t filter_push(filter_t *f, int32_t x);

/* Threshold alarm with hysteresis so a value hovering at the limit does not toggle the alarm. */
typedef enum { ALARM_NORMAL = 0, ALARM_HIGH, ALARM_LOW } alarm_state_t;
typedef struct {
    int32_t high, low, hyst;   /* centi-units */
    alarm_state_t state;
} alarm_t;

void alarm_init(alarm_t *a, int32_t high, int32_t low, int32_t hyst);
alarm_state_t alarm_update(alarm_t *a, int32_t value);
const char *alarm_name(alarm_state_t s);
#endif
