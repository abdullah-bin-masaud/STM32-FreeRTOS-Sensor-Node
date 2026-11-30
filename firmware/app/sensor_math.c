#include "sensor_math.h"

int32_t si7021_temp_centi(uint16_t code) {
    /* T = 175.72 * code / 65536 - 46.85  ->  centi: (17572 * code >> 16) - 4685 */
    return (int32_t)(((int64_t)17572 * code) >> 16) - 4685;
}

int32_t si7021_rh_centi(uint16_t code) {
    /* RH = 125 * code / 65536 - 6 */
    int32_t rh = (int32_t)(((int64_t)12500 * code) >> 16) - 600;
    if (rh < 0) rh = 0;
    if (rh > 10000) rh = 10000;
    return rh;
}

static int32_t median3(int32_t a, int32_t b, int32_t c) {
    if ((a <= b && b <= c) || (c <= b && b <= a)) return b;
    if ((b <= a && a <= c) || (c <= a && a <= b)) return a;
    return c;
}

void filter_init(filter_t *f) {
    for (int i = 0; i < FILTER_N; i++) f->win[i] = 0;
    f->count = f->idx = f->n3 = f->i3 = 0;
    f->sum = 0;
}

int32_t filter_push(filter_t *f, int32_t x) {
    /* median of the last 3 raw samples removes single-sample spikes (bad reads, EMI) */
    f->last3[f->i3] = x;
    f->i3 = (uint8_t)((f->i3 + 1) % 3);
    if (f->n3 < 3) f->n3++;
    int32_t m = (f->n3 >= 3) ? median3(f->last3[0], f->last3[1], f->last3[2]) : x;
    if (f->count == FILTER_N) f->sum -= f->win[f->idx];
    else f->count++;
    f->win[f->idx] = m;
    f->sum += m;
    f->idx = (uint8_t)((f->idx + 1) % FILTER_N);
    return (int32_t)(f->sum / f->count);
}

void alarm_init(alarm_t *a, int32_t high, int32_t low, int32_t hyst) {
    a->high = high; a->low = low; a->hyst = hyst; a->state = ALARM_NORMAL;
}

alarm_state_t alarm_update(alarm_t *a, int32_t v) {
    switch (a->state) {
    case ALARM_NORMAL:
        if (v >= a->high) a->state = ALARM_HIGH;
        else if (v <= a->low) a->state = ALARM_LOW;
        break;
    case ALARM_HIGH:
        if (v < a->high - a->hyst) a->state = (v <= a->low) ? ALARM_LOW : ALARM_NORMAL;
        break;
    case ALARM_LOW:
        if (v > a->low + a->hyst) a->state = (v >= a->high) ? ALARM_HIGH : ALARM_NORMAL;
        break;
    }
    return a->state;
}

const char *alarm_name(alarm_state_t s) {
    return s == ALARM_HIGH ? "HIGH" : s == ALARM_LOW ? "LOW" : "NORMAL";
}
