#ifndef BOARD_H
#define BOARD_H
#include "stm32f4xx.h"

/* STM32F4-Discovery wiring
 *   USART2  PA2 (TX) / PA3 (RX), 115200 8N1   -> host or USB-serial adapter
 *   I2C1    PB6 (SCL) / PB7 (SDA), 100 kHz    -> Si7021 temperature/humidity sensor (address 0x40)
 *   LEDs    PD12 green, PD13 orange, PD14 red, PD15 blue */
typedef enum { LED_GREEN = 12, LED_ORANGE = 13, LED_RED = 14, LED_BLUE = 15 } led_t;

void board_init(void);
void led_set(led_t led, int on);
void led_toggle(led_t led);
#endif
