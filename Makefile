# ==============================================================================
# Makefile — Borda Environmental Sensing Firmware (Host / Mock Build)
#
# Builds the firmware for the host machine (macOS / Linux) using the mock
# sensor data implementation.  This allows full logic testing without
# any hardware.
#
# Usage:
#   make           — build the firmware binary
#   make run       — build and run (full-speed, ~30 s to first BLE report)
#   make fast      — build and run in accelerated mode (10× faster)
#   make clean     — remove build artefacts
#
# On a real MCU toolchain, replace CC with arm-none-eabi-gcc and add the
# appropriate CPU flags, linker script, and flash target.
# ==============================================================================

CC      = gcc
CFLAGS  = -Wall -Wextra -Wpedantic -std=c11 \
           -I./Core/Inc \
           -g -O0
LDFLAGS = -lm

# Accelerated mode: 10× speed factor so 30-second BLE reports fire in ~3 s
CFLAGS_FAST = $(CFLAGS) -DMOCK_FAST_RUN

SRC_DIR = Core/Src
INC_DIR = Core/Inc

SRCS = $(SRC_DIR)/main.c     \
       $(SRC_DIR)/app.c      \
       $(SRC_DIR)/platform.c \
       $(SRC_DIR)/sensors.c  \
       $(SRC_DIR)/filter.c   \
       $(SRC_DIR)/buffer.c   \
       $(SRC_DIR)/stats.c    \
       $(SRC_DIR)/ble_adv.c

TARGET      = borda_firmware
TARGET_FAST = borda_firmware_fast

.PHONY: all run fast clean

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
	@echo "Build OK → ./$(TARGET)"

$(TARGET_FAST): $(SRCS)
	$(CC) $(CFLAGS_FAST) -o $@ $^ $(LDFLAGS)
	@echo "Fast build OK → ./$(TARGET_FAST)"

run: $(TARGET)
	./$(TARGET)

fast: $(TARGET_FAST)
	./$(TARGET_FAST)

clean:
	rm -f $(TARGET) $(TARGET_FAST)
