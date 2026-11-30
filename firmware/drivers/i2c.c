#include "i2c.h"

#include "FreeRTOS.h"
#include "board.h"
#include "semphr.h"
#include "task.h"

#define I2C_TIMEOUT_MS 20
static SemaphoreHandle_t bus_mutex;

void i2c_init(void) {
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;
    (void)RCC->APB1ENR;
    /* PB6 = SCL, PB7 = SDA: alternate function 4, open-drain, pull-ups */
    GPIOB->MODER = (GPIOB->MODER & ~((3u << 12) | (3u << 14))) | (2u << 12) | (2u << 14);
    GPIOB->OTYPER |= (1u << 6) | (1u << 7);
    GPIOB->PUPDR = (GPIOB->PUPDR & ~((3u << 12) | (3u << 14))) | (1u << 12) | (1u << 14);
    GPIOB->AFR[0] = (GPIOB->AFR[0] & ~((0xFu << 24) | (0xFu << 28))) | (4u << 24) | (4u << 28);

    I2C1->CR1 = I2C_CR1_SWRST;   /* clean state after a reset in the middle of a transfer */
    I2C1->CR1 = 0;
    uint32_t mhz = SystemCoreClock / 1000000u;
    I2C1->CR2 = mhz;                                   /* APB1 clock in MHz */
    I2C1->CCR = SystemCoreClock / (2u * 100000u);      /* standard mode 100 kHz */
    I2C1->TRISE = mhz + 1u;                            /* 1000 ns max rise time */
    I2C1->CR1 = I2C_CR1_PE;
    bus_mutex = xSemaphoreCreateMutex();
}

/* Wait until (SR1 & flag) is set. Fails fast on NACK (AF) or bus error. */
static i2c_status_t wait_flag(uint32_t flag) {
    TickType_t start = xTaskGetTickCount();
    while (!(I2C1->SR1 & flag)) {
        if (I2C1->SR1 & I2C_SR1_AF) { I2C1->SR1 &= ~I2C_SR1_AF; return I2C_ERR_NACK; }
        if (I2C1->SR1 & (I2C_SR1_BERR | I2C_SR1_ARLO)) {
            I2C1->SR1 &= ~(I2C_SR1_BERR | I2C_SR1_ARLO);
            return I2C_ERR_BUS;
        }
        if ((xTaskGetTickCount() - start) > pdMS_TO_TICKS(I2C_TIMEOUT_MS)) return I2C_ERR_TIMEOUT;
    }
    return I2C_OK;
}

static i2c_status_t start(uint8_t addr7, int read) {
    I2C1->CR1 |= I2C_CR1_START;
    i2c_status_t s = wait_flag(I2C_SR1_SB);
    if (s != I2C_OK) return s;
    I2C1->DR = (uint8_t)((addr7 << 1) | (read ? 1u : 0u));
    s = wait_flag(I2C_SR1_ADDR);
    return s;
}

static void clear_addr(void) {
    (void)I2C1->SR1;
    (void)I2C1->SR2;   /* reading SR1 then SR2 clears ADDR */
}

static void stop(void) { I2C1->CR1 |= I2C_CR1_STOP; }

static i2c_status_t do_write(uint8_t addr7, const uint8_t *data, size_t len, int send_stop) {
    i2c_status_t s = start(addr7, 0);
    if (s != I2C_OK) { stop(); return s; }
    clear_addr();
    for (size_t i = 0; i < len; i++) {
        if ((s = wait_flag(I2C_SR1_TXE)) != I2C_OK) { stop(); return s; }
        I2C1->DR = data[i];
    }
    s = wait_flag(I2C_SR1_BTF);
    if (send_stop || s != I2C_OK) stop();
    return s;
}

static i2c_status_t do_read(uint8_t addr7, uint8_t *data, size_t len) {
    if (len == 0) return I2C_OK;
    I2C1->CR1 |= I2C_CR1_ACK;
    i2c_status_t s = start(addr7, 1);
    if (s != I2C_OK) { stop(); return s; }
    if (len == 1) I2C1->CR1 &= ~I2C_CR1_ACK;   /* single byte: NACK it */
    clear_addr();
    for (size_t i = 0; i < len; i++) {
        if (i == len - 1) {                     /* last byte: NACK + STOP */
            I2C1->CR1 &= ~I2C_CR1_ACK;
            stop();
        }
        if ((s = wait_flag(I2C_SR1_RXNE)) != I2C_OK) { stop(); return s; }
        data[i] = (uint8_t)I2C1->DR;
    }
    return I2C_OK;
}

i2c_status_t i2c_write(uint8_t addr7, const uint8_t *data, size_t len) {
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    i2c_status_t s = do_write(addr7, data, len, 1);
    xSemaphoreGive(bus_mutex);
    return s;
}

i2c_status_t i2c_read(uint8_t addr7, uint8_t *data, size_t len) {
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    i2c_status_t s = do_read(addr7, data, len);
    xSemaphoreGive(bus_mutex);
    return s;
}

i2c_status_t i2c_write_read(uint8_t addr7, const uint8_t *wr, size_t wlen, uint8_t *rd, size_t rlen) {
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    i2c_status_t s = do_write(addr7, wr, wlen, 0);   /* no STOP: repeated START follows */
    if (s == I2C_OK) s = do_read(addr7, rd, rlen);
    xSemaphoreGive(bus_mutex);
    return s;
}

const char *i2c_status_name(i2c_status_t s) {
    switch (s) {
    case I2C_OK: return "ok";
    case I2C_ERR_NACK: return "nack";
    case I2C_ERR_TIMEOUT: return "timeout";
    default: return "bus error";
    }
}
