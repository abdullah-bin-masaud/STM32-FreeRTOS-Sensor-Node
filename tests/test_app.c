/* Host unit tests for the hardware-independent firmware modules (run on the PC with gcc). */
#include <stdio.h>
#include <string.h>

#include "cli.h"
#include "crc.h"
#include "ringbuf.h"
#include "sensor_math.h"
#include "telemetry.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); checks++; \
    if (_a != _b) { failures++; printf("FAIL %s:%d: %s == %lld, expected %lld\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)

static void test_crc(void) {
    const uint8_t beef[] = {0xBE, 0xEF}, t[] = {0x66, 0x50};
    CHECK_EQ(crc8_si70xx(beef, 2), 0x13);            /* reference values computed independently in Python */
    CHECK_EQ(crc8_si70xx(t, 2), 0x71);
    CHECK_EQ(crc16_ccitt((const uint8_t *)"123456789", 9), 0x29B1);  /* standard CRC-16/CCITT-FALSE check value */
}

static void test_ringbuf(void) {
    uint8_t mem[8], b;
    ringbuf_t rb;
    CHECK(!ringbuf_init(&rb, mem, 6));               /* not a power of two */
    CHECK(ringbuf_init(&rb, mem, 8));
    CHECK(!ringbuf_get(&rb, &b));
    for (int i = 0; i < 7; i++) CHECK(ringbuf_put(&rb, (uint8_t)i));
    CHECK(!ringbuf_put(&rb, 99));                    /* capacity - 1 usable slots */
    CHECK_EQ(rb.dropped, 1);
    CHECK_EQ(ringbuf_count(&rb), 7);
    for (int i = 0; i < 7; i++) { CHECK(ringbuf_get(&rb, &b)); CHECK_EQ(b, i); }
    for (int round = 0; round < 100; round++) {      /* wrap-around many times */
        CHECK(ringbuf_put(&rb, (uint8_t)round));
        CHECK(ringbuf_get(&rb, &b) && b == (uint8_t)round);
    }
}

static void test_conversions(void) {
    CHECK_EQ(si7021_temp_centi(0x6650), 2337);        /* 23.38 degC (datasheet formula: 23.378) */
    CHECK_EQ(si7021_rh_centi(0x7C80), 5479);          /* 54.79 %RH */
    CHECK_EQ(si7021_temp_centi(0x0000), -4685);       /* sensor minimum */
    CHECK_EQ(si7021_rh_centi(0x0000), 0);             /* clamped (formula gives -6 %) */
    CHECK_EQ(si7021_rh_centi(0xFFFF), 10000);         /* clamped (formula gives 119 %) */
}

static void test_filter(void) {
    filter_t f;
    filter_init(&f);
    for (int i = 0; i < 20; i++) filter_push(&f, 2500);
    CHECK_EQ(filter_push(&f, 9000), 2500);            /* single spike rejected by the median */
    CHECK_EQ(filter_push(&f, 2500), 2500);
    int32_t v = 0;
    for (int i = 0; i < 12; i++) v = filter_push(&f, 3000);  /* real step change is followed */
    CHECK_EQ(v, 3000);
}

static void test_alarm(void) {
    alarm_t a;
    alarm_init(&a, 3000, 1000, 50);                   /* high 30.00, low 10.00, hysteresis 0.50 */
    CHECK_EQ(alarm_update(&a, 2500), ALARM_NORMAL);
    CHECK_EQ(alarm_update(&a, 3000), ALARM_HIGH);
    CHECK_EQ(alarm_update(&a, 2960), ALARM_HIGH);     /* inside hysteresis band: stays HIGH */
    CHECK_EQ(alarm_update(&a, 2949), ALARM_NORMAL);
    CHECK_EQ(alarm_update(&a, 900), ALARM_LOW);
    CHECK_EQ(alarm_update(&a, 1040), ALARM_LOW);
    CHECK_EQ(alarm_update(&a, 1051), ALARM_NORMAL);
    CHECK(strcmp(alarm_name(ALARM_HIGH), "HIGH") == 0);
}

static void test_telemetry(void) {
    sample_t s = {.seq = 513, .temp_centi = -1234, .rh_centi = 4567, .temp_avg_centi = -1200, .alarm = ALARM_LOW,
                  .uptime_ms = 123456789u, .i2c_errors = 3}, out;
    uint8_t frame[64];
    size_t n = tlm_encode_sample(&s, frame, sizeof frame);
    CHECK_EQ(n, 21);
    CHECK_EQ(tlm_encode_sample(&s, frame, 10), 0);   /* buffer too small */
    tlm_decoder_t d;
    tlm_decoder_init(&d);
    int got = 0;
    const uint8_t noise[] = {0x00, 0xAA, 0x13, 0x55, 0xFF};   /* garbage before the frame must be skipped */
    for (size_t i = 0; i < sizeof noise; i++) got += tlm_decode_byte(&d, noise[i], &out);
    for (size_t i = 0; i < n; i++) got += tlm_decode_byte(&d, frame[i], &out);
    CHECK_EQ(got, 1);
    CHECK_EQ(out.seq, 513); CHECK_EQ(out.temp_centi, -1234); CHECK_EQ(out.rh_centi, 4567);
    CHECK_EQ(out.temp_avg_centi, -1200); CHECK_EQ(out.alarm, ALARM_LOW); CHECK_EQ(out.uptime_ms, 123456789u);
    CHECK_EQ(out.i2c_errors, 3);
    frame[8] ^= 0x01;                                 /* corrupt one bit: CRC must reject the frame */
    got = 0;
    for (size_t i = 0; i < n; i++) got += tlm_decode_byte(&d, frame[i], &out);
    CHECK_EQ(got, 0);
    CHECK_EQ(d.crc_errors, 1);
}

static void test_cli(void) {
    int32_t v;
    CHECK(parse_centi("30.5", &v) == 0 && v == 3050);
    CHECK(parse_centi("-12.34", &v) == 0 && v == -1234);
    CHECK(parse_centi("7", &v) == 0 && v == 700);
    CHECK(parse_centi("abc", &v) != 0);
    CHECK(parse_centi("1.2x", &v) != 0);
    cmd_t c = cli_parse("set high 30.5");
    CHECK(c.id == CMD_SET_HIGH && c.value == 3050);
    c = cli_parse("  set low -5");
    CHECK(c.id == CMD_SET_LOW && c.value == -500);
    c = cli_parse("period 500");
    CHECK(c.id == CMD_SET_PERIOD && c.value == 500);
    CHECK(cli_parse("period 5").id == CMD_ERROR);    /* below 100 ms */
    CHECK(cli_parse("mode bin").id == CMD_MODE_BIN);
    CHECK(cli_parse("status").id == CMD_STATUS);
    CHECK(cli_parse("statusx").id == CMD_ERROR);
    CHECK(cli_parse("").id == CMD_NONE);
    CHECK(cli_parse("set high").id == CMD_ERROR);
}

int main(void) {
    test_crc();
    test_ringbuf();
    test_conversions();
    test_filter();
    test_alarm();
    test_telemetry();
    test_cli();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
