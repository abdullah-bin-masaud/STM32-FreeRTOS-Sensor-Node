#include "board.h"

void board_init(void) {
    /* Clock: the default 16 MHz HSI is used (SystemCoreClock = 16 MHz), enough for this node. */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIODEN;
    (void)RCC->AHB1ENR;  /* read back so the clock is running before the ports are touched */
    /* PD12..PD15 push-pull outputs */
    GPIOD->MODER = (GPIOD->MODER & ~(0xFFu << 24)) | (0x55u << 24);
    GPIOD->ODR &= ~(0xFu << 12);
}

void led_set(led_t led, int on) { GPIOD->BSRR = on ? (1u << led) : (1u << (led + 16)); }

void led_toggle(led_t led) { GPIOD->ODR ^= (1u << led); }
