# STM32 FreeRTOS Environmental Sensor Node

[![firmware](https://github.com/abdullah-bin-masaud/STM32-FreeRTOS-Sensor-Node/actions/workflows/ci.yml/badge.svg)](https://github.com/abdullah-bin-masaud/STM32-FreeRTOS-Sensor-Node/actions/workflows/ci.yml)
![MCU](https://img.shields.io/badge/MCU-STM32F407%20(Cortex--M4F)-03234B) ![RTOS](https://img.shields.io/badge/FreeRTOS-V11.1-green)
![C](https://img.shields.io/badge/C11-register--level%20drivers-blue) ![License](https://img.shields.io/badge/license-MIT-green)

Production-style firmware for a temperature/humidity monitoring node: **FreeRTOS** tasks, **register-level
drivers** written from the reference manual (no vendor HAL: I2C master with timeouts, interrupt-driven UART,
GPIO), a **Si7021** sensor driver with CRC checking, digital filtering, **threshold alarms with hysteresis**,
a **UART command line**, and a **CRC-protected binary telemetry protocol** with a Python decoder.

It is tested at three levels on every push: host unit tests (with sanitizers), the firmware build for the real
board, and a **full simulation of the board in Renode** that boots the real ELF, feeds the virtual sensor
temperature changes and types CLI commands.

## Results

| Check | Result |
|---|---|
| Firmware size (`-Os`) | **18.5 KB flash, 27 KB RAM** (24 KB of it is the FreeRTOS heap; 17 KB still free at run time) |
| Host unit tests | **272 checks pass** (CRC, ring buffer, sensor maths, filter, alarm, telemetry, CLI parser) with AddressSanitizer + UBSan |
| Renode scenario (STM32F4-Discovery + Si7021) | **11 / 11 checks pass**: boot, 1 s sampling without drift, NORMAL -> HIGH -> NORMAL -> LOW alarm sequence, CLI, 0 I2C errors, no stack overflow |
| Stack headroom after the scenario | sensor 302, report 206, cli 202 words free |

Simulated console output ([full log](docs/sim_uart_log.txt)):
```
Sensor node v1.0.0 | STM32F407 @ 16 MHz | FreeRTOS V11.1.0
#0 t=1.020s T=24.49C avg=24.49C RH=47.99% alarm=NORMAL
#1 t=2.020s T=24.49C avg=24.49C RH=47.99% alarm=NORMAL
...                                                         <- virtual sensor heated to 35 C
#8 t=9.020s T=34.99C avg=31.05C RH=47.99% alarm=HIGH
...
#14 t=15.020s T=34.99C avg=34.99C RH=47.99% alarm=HIGH
ok                                                          <- reply to 'set high 40' typed into the UART
...                                                         <- cooled to 5 C
#25 t=26.020s T=4.99C avg=8.74C RH=79.99% alarm=LOW
...
samples=31 i2c_errors=0 crc_errors=0 rx_dropped=0 heap_free=17264
```

## Architecture
```mermaid
flowchart LR
    SI[Si7021<br/>I2C 0x40] -- I2C1 100 kHz --> ST[sensor task<br/>prio 3<br/>vTaskDelayUntil]
    ST -- "filter + alarm<br/>sample_t" --> Q[(queue x8)]
    Q --> RT[report task<br/>prio 2]
    RT -- text or binary frames --> TX[USART2 TX<br/>mutex]
    RT --> LED[alarm LEDs]
    RX[USART2 RX IRQ] -- ring buffer +<br/>task notification --> CLI[cli task<br/>prio 1]
    CLI -- thresholds, period, mode --> CFG[(config)]
    CFG --> ST
    TIM[software timer] --> HB[heartbeat LED]
```

| Task | Priority | Stack | Job |
|---|---|---|---|
| `sensor` | 3 | 384 words | measures every `period` ms with `vTaskDelayUntil` (no drift), median-of-3 + moving-average filter, alarm state machine, posts to the queue; failed reads are counted, never reported as data |
| `report` | 2 | 384 words | prints a text line or a binary frame per sample, drives green/red/blue LEDs |
| `cli` | 1 | 384 words | sleeps until the RX interrupt notifies it, line editing, commands |
| timer service | 4 | 256 words | 2 Hz heartbeat LED |

### Design choices
- **ISR to task**: the USART2 interrupt only pushes bytes into a lock-free single-producer ring buffer and
  calls `vTaskNotifyGiveFromISR`; all parsing happens in task context. Its NVIC priority (6) is below
  `configMAX_SYSCALL_INTERRUPT_PRIORITY` (5), as FreeRTOS requires for `FromISR` calls.
- **Shared resources**: the I2C bus and UART TX are each guarded by a mutex, so lines from different tasks never mix.
- **Robust I2C**: every wait has a 20 ms timeout and checks NACK / bus-error / arbitration-lost flags, so a
  missing or stuck sensor produces an error count instead of a hang.
- **Data integrity**: sensor readings are verified with the Si7021 CRC-8; telemetry frames carry sync bytes
  and CRC-16/CCITT, and the decoder resynchronises after noise.
- **Fail loudly**: stack-overflow, malloc-failure and `configASSERT` hooks print a FATAL message and turn the red LED on.
- **Testable by design**: everything that is not register access (`firmware/app/` except `main.c`) is plain C11
  and unit-tested on the PC.

## Hardware
STM32F4-Discovery (STM32F407VG) + Si7021 breakout; any USB-serial adapter for the console.

| Signal | Pin | Notes |
|---|---|---|
| USART2 TX / RX | PA2 / PA3 | 115200 8N1 |
| I2C1 SCL / SDA | PB6 / PB7 | 4.7 k pull-ups to 3.3 V (internal pull-ups enabled as a fallback) |
| LEDs | PD12 green (normal), PD13 orange (heartbeat), PD14 red (HIGH / fatal), PD15 blue (LOW) | on-board |

Porting to a "Black Pill" (STM32F401/F411): change the device header define, linker script sizes and LED pin.

## CLI
```
help | status | stats | set high <degC> | set low <degC> | period <ms> | mode text|bin
```
`mode bin` switches to binary frames; decode them on the PC with `python tools/telemetry.py COM5`.

## Build, test, flash
```bash
sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi make   # + stlink-tools to flash
make test        # host unit tests + Python decoder tests
make fw          # firmware/build/sensor_node.elf and .bin
make sim         # SIM build + Renode scenario (needs Renode: https://renode.io)
make flash       # st-flash to a connected board
```
Interactive simulation with a UART window: `renode renode/sensor_node.resc`, then change the virtual sensor
with `sysbus.i2c1.si7021 Temperature 33`.

Note on the `SIM=1` build: Renode's Si70xx model returns correct measurements but sends `0x00` instead of the
CRC byte, so the simulation build skips the CRC comparison. The hardware build always checks it.

## Project layout
```
firmware/app/       main.c (tasks) + portable modules: crc, ringbuf, sensor_math (conversions, filter, alarm), telemetry, cli
firmware/drivers/   board (clock, GPIO, LEDs), uart, i2c, si7021, syscalls
firmware/rtos/      FreeRTOSConfig.h
firmware/board/     linker script
tests/              host unit tests (C) and decoder tests (Python)
tools/              sim_test.py (Renode scenario checker), telemetry.py (decoder + serial monitor)
renode/             interactive script and automated scenario
third_party/        FreeRTOS-Kernel (MIT), CMSIS core + ST device headers (Apache-2.0)
```

## License
MIT for this project; third-party code keeps its own licence (see `third_party/README.md`).
