# ==============================================================================
# Makefile — EnvSense Environmental Sensing Firmware (Host / Mock Build)
#
# Builds the firmware for the host machine (macOS / Linux) using the mock
# sensor data implementation.  This allows full logic testing without
# any hardware.
#
# Usage:
#   make           — build the firmware binary
#   make run       — build and run (full-speed, ~30 s to first BLE report)
#   make fast      — build and run in accelerated mode (10× faster)
#   make test      — build and run the unit-test suite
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

# ------------------------------------------------------------------------------
# Test build — links only the pure-logic modules and provides platform stubs.
# Excluded from test build: main.c  app.c  platform.c  sensors.c
# ------------------------------------------------------------------------------

TEST_DIR  = tests
TEST_SRCS = $(TEST_DIR)/test_main.c    \
            $(TEST_DIR)/test_filter.c  \
            $(TEST_DIR)/test_buffer.c  \
            $(TEST_DIR)/test_stats.c   \
            $(TEST_DIR)/test_ble_adv.c \
            $(TEST_DIR)/test_stubs.c   \
            $(SRC_DIR)/filter.c        \
            $(SRC_DIR)/buffer.c        \
            $(SRC_DIR)/stats.c         \
            $(SRC_DIR)/ble_adv.c

TARGET_TEST = envs_test

.PHONY: all run fast test clean

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
	@echo "Build OK → ./$(TARGET)"

$(TARGET_FAST): $(SRCS)
	$(CC) $(CFLAGS_FAST) -o $@ $^ $(LDFLAGS)
	@echo "Fast build OK → ./$(TARGET_FAST)"

$(TARGET_TEST): $(TEST_SRCS)
	$(CC) $(CFLAGS) -I$(TEST_DIR) -o $@ $^ $(LDFLAGS)
	@echo "Test build OK → ./$(TARGET_TEST)"

run: $(TARGET)
	./$(TARGET)

fast: $(TARGET_FAST)
	./$(TARGET_FAST)

test: $(TARGET_TEST)
	./$(TARGET_TEST)

clean:
	rm -f $(TARGET) $(TARGET_FAST) $(TARGET_TEST)
