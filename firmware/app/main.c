/* Environmental sensor node: STM32F407 + FreeRTOS + Si7021 (I2C), telemetry and CLI over UART.
 *
 *  Task        Prio  Role
 *  sensor      3     samples the Si7021 every `period` ms (vTaskDelayUntil: no drift), filters, checks alarms
 *  report      2     receives samples from a queue, prints text lines or binary frames, drives the alarm LEDs
 *  cli         1     line editor + commands over UART (woken by the RX interrupt through a task notification)
 *  timer svc   4     heartbeat LED (software timer)
 */
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "board.h"
#include "cli.h"
#include "i2c.h"
#include "queue.h"
#include "sensor_math.h"
#include "si7021.h"
#include "task.h"
#include "telemetry.h"
#include "timers.h"
#include "uart.h"

#define FW_VERSION "1.0.0"

typedef struct {
    volatile int32_t high_centi, low_centi;
    volatile uint32_t period_ms;
    volatile int binary;
} config_t;

static config_t cfg = {.high_centi = 3000, .low_centi = 1000, .period_ms = 1000, .binary = 0};
static QueueHandle_t sample_q;
static TaskHandle_t h_sensor, h_report, h_cli;
static volatile uint32_t samples_taken, i2c_errors, crc_errors;

static uint32_t uptime_ms(void) { return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS); }

static void print_centi(const char *label, int32_t v, const char *unit) {
    int32_t a = v < 0 ? -v : v;
    uart_printf("%s%s%ld.%02ld%s", label, v < 0 ? "-" : "", (long)(a / 100), (long)(a % 100), unit);
}

/* ------------------------------------------------------------------ sensor task */
static void sensor_task(void *arg) {
    (void)arg;
    filter_t filt;
    alarm_t alarm;
    filter_init(&filt);
    alarm_init(&alarm, cfg.high_centi, cfg.low_centi, 50);
    if (si7021_reset() != SI7021_OK) uart_printf("[warn] Si7021 not responding at 0x%02X\r\n", SI7021_ADDR);
    TickType_t last = xTaskGetTickCount();
    uint16_t seq = 0;
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(cfg.period_ms));
        alarm.high = cfg.high_centi;
        alarm.low = cfg.low_centi;
        int32_t t = 0, rh = 0;
        si7021_status_t st = si7021_measure(&t, &rh);
        if (st != SI7021_OK) {
            uint32_t errs = (st == SI7021_ERR_CRC) ? ++crc_errors : ++i2c_errors;
            if (errs <= 3 || errs % 10 == 0) {  /* rate-limited so a missing sensor does not flood the console */
                const uint8_t *raw = si7021_last_raw();
                uart_printf("[warn] sensor read failed (%s, %lu so far) raw=%02X %02X %02X\r\n",
                            st == SI7021_ERR_CRC ? "crc mismatch" : i2c_status_name(si7021_last_i2c_error()),
                            (unsigned long)errs, raw[0], raw[1], raw[2]);
            }
            continue;   /* a failed read is counted, never reported as data */
        }
        samples_taken++;
        int32_t avg = filter_push(&filt, t);
        sample_t s = {.seq = seq++, .temp_centi = (int16_t)t, .rh_centi = (uint16_t)rh,
                      .temp_avg_centi = (int16_t)avg, .alarm = (uint8_t)alarm_update(&alarm, avg),
                      .uptime_ms = uptime_ms(), .i2c_errors = (uint16_t)(i2c_errors + crc_errors)};
        if (xQueueSend(sample_q, &s, 0) != pdPASS) { /* report task busy: drop, the next one will follow */ }
    }
}

/* ------------------------------------------------------------------ report task */
static void report_task(void *arg) {
    (void)arg;
    sample_t s;
    uint8_t frame[32];
    for (;;) {
        if (xQueueReceive(sample_q, &s, portMAX_DELAY) != pdPASS) continue;
        led_set(LED_GREEN, s.alarm == ALARM_NORMAL);
        led_set(LED_RED, s.alarm == ALARM_HIGH);
        led_set(LED_BLUE, s.alarm == ALARM_LOW);
        if (cfg.binary) {
            size_t n = tlm_encode_sample(&s, frame, sizeof frame);
            uart_write(frame, n);
        } else {
            uart_printf("#%u t=%lu.%03lus ", s.seq, (unsigned long)(s.uptime_ms / 1000), (unsigned long)(s.uptime_ms % 1000));
            print_centi("T=", s.temp_centi, "C ");
            print_centi("avg=", s.temp_avg_centi, "C ");
            print_centi("RH=", s.rh_centi, "% ");
            uart_printf("alarm=%s\r\n", alarm_name((alarm_state_t)s.alarm));
        }
    }
}

/* ------------------------------------------------------------------ CLI task */
static void print_help(void) {
    uart_printf("commands: help | status | stats | set high <degC> | set low <degC> | period <ms> | mode text|bin\r\n");
}

static void execute(const char *line) {
    cmd_t c = cli_parse(line);
    switch (c.id) {
    case CMD_NONE: break;
    case CMD_HELP: print_help(); break;
    case CMD_STATUS:
        print_centi("high=", cfg.high_centi, "C ");
        print_centi("low=", cfg.low_centi, "C ");
        uart_printf("period=%lums mode=%s uptime=%lus\r\n", (unsigned long)cfg.period_ms, cfg.binary ? "bin" : "text",
                    (unsigned long)(uptime_ms() / 1000));
        break;
    case CMD_STATS:
        uart_printf("samples=%lu i2c_errors=%lu crc_errors=%lu rx_dropped=%lu heap_free=%u\r\n",
                    (unsigned long)samples_taken, (unsigned long)i2c_errors, (unsigned long)crc_errors,
                    (unsigned long)uart_rx_dropped(), (unsigned)xPortGetFreeHeapSize());
        uart_printf("stack headroom (words): sensor=%u report=%u cli=%u\r\n",
                    (unsigned)uxTaskGetStackHighWaterMark(h_sensor), (unsigned)uxTaskGetStackHighWaterMark(h_report),
                    (unsigned)uxTaskGetStackHighWaterMark(h_cli));
        break;
    case CMD_SET_HIGH:
        if (c.value <= cfg.low_centi) { uart_printf("error: high must be above low\r\n"); break; }
        cfg.high_centi = c.value; uart_printf("ok\r\n"); break;
    case CMD_SET_LOW:
        if (c.value >= cfg.high_centi) { uart_printf("error: low must be below high\r\n"); break; }
        cfg.low_centi = c.value; uart_printf("ok\r\n"); break;
    case CMD_SET_PERIOD: cfg.period_ms = (uint32_t)c.value; uart_printf("ok\r\n"); break;
    case CMD_MODE_TEXT: cfg.binary = 0; uart_printf("ok\r\n"); break;
    case CMD_MODE_BIN: cfg.binary = 1; break;
    default: uart_printf("error: unknown command (type help)\r\n"); break;
    }
}

static void cli_task(void *arg) {
    (void)arg;
    char line[64];
    size_t n = 0;
    uint8_t b;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        while (uart_read_byte(&b)) {
            if (b == '\r' || b == '\n') {
                if (n) { line[n] = '\0'; execute(line); n = 0; }
            } else if ((b == 0x08 || b == 0x7F) && n) {
                n--;   /* backspace */
            } else if (b >= 0x20 && b < 0x7F && n < sizeof line - 1) {
                line[n++] = (char)b;
            }
        }
    }
}

static void heartbeat(TimerHandle_t t) { (void)t; led_toggle(LED_ORANGE); }

/* ------------------------------------------------------------------ fault handling */
void app_fatal(const char *what) {
    taskDISABLE_INTERRUPTS();
    led_set(LED_RED, 1);
    const char *p = "\r\n[FATAL] ";
    while (*p) { while (!(USART2->SR & USART_SR_TXE)) { } USART2->DR = (uint8_t)*p++; }
    while (*what) { while (!(USART2->SR & USART_SR_TXE)) { } USART2->DR = (uint8_t)*what++; }
    for (;;) { }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name) { (void)task; app_fatal(name); }
void vApplicationMallocFailedHook(void) { app_fatal("heap exhausted"); }

int main(void) {
    board_init();
    uart_init(115200);
    i2c_init();
    uart_printf("\r\nSensor node v" FW_VERSION " | STM32F407 @ %lu MHz | FreeRTOS " tskKERNEL_VERSION_NUMBER "\r\n",
                (unsigned long)(SystemCoreClock / 1000000u));
    print_help();

    sample_q = xQueueCreate(8, sizeof(sample_t));
    configASSERT(sample_q);
    configASSERT(xTaskCreate(sensor_task, "sensor", 384, NULL, 3, &h_sensor) == pdPASS);
    configASSERT(xTaskCreate(report_task, "report", 384, NULL, 2, &h_report) == pdPASS);
    configASSERT(xTaskCreate(cli_task, "cli", 384, NULL, 1, &h_cli) == pdPASS);
    uart_attach_rx_task(h_cli);
    TimerHandle_t hb = xTimerCreate("hb", pdMS_TO_TICKS(500), pdTRUE, NULL, heartbeat);
    configASSERT(hb && xTimerStart(hb, 0) == pdPASS);

    vTaskStartScheduler();
    app_fatal("scheduler returned");
}
