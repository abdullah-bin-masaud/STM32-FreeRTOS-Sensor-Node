# Firmware build for STM32F407 (arm-none-eabi-gcc, newlib-nano). Output: build/sensor_node.elf/.bin/.map
TARGET  := sensor_node
BUILD   := build
TP      := ../third_party
RTOS    := $(TP)/FreeRTOS-Kernel
CMSIS   := $(TP)/CMSIS

CC      := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
SIZE    := arm-none-eabi-size

CPU     := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS    := -DSTM32F407xx
# SIM=1: build for the Renode simulator (its Si7021 model does not compute the CRC byte)
ifeq ($(SIM),1)
DEFS    += -DSI7021_SKIP_CRC
BUILD   := build-sim
endif
INC     := -Iapp -Idrivers -Irtos -I$(RTOS)/include -I$(RTOS)/portable/GCC/ARM_CM4F \
           -I$(CMSIS)/Core/Include -I$(CMSIS)/Device/ST/STM32F4/Include
CFLAGS  := $(CPU) $(DEFS) $(INC) -std=c11 -Os -g3 -Wall -Wextra -ffunction-sections -fdata-sections
LDFLAGS := $(CPU) -Tboard/stm32f407vg.ld --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections \
           -Wl,-Map=$(BUILD)/$(TARGET).map -Wl,--print-memory-usage

SRC := $(wildcard app/*.c) $(wildcard drivers/*.c) \
       $(RTOS)/tasks.c $(RTOS)/queue.c $(RTOS)/list.c $(RTOS)/timers.c \
       $(RTOS)/portable/GCC/ARM_CM4F/port.c $(RTOS)/portable/MemMang/heap_4.c \
       $(CMSIS)/Device/ST/STM32F4/Source/system_stm32f4xx.c
ASM := $(CMSIS)/Device/ST/STM32F4/Source/startup_stm32f407xx.s
OBJ := $(addprefix $(BUILD)/,$(notdir $(SRC:.c=.o) $(ASM:.s=.o)))
vpath %.c $(sort $(dir $(SRC)))
vpath %.s $(dir $(ASM))

all: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $(BUILD)/$(TARGET).bin
	$(SIZE) $<

$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.s | $(BUILD)
	$(CC) $(CPU) -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJ)
	$(CC) $(OBJ) $(LDFLAGS) -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
