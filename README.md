# Borda Environmental Sensing Firmware

A firmware prototype for a BLE-enabled environmental sensing device. The device
samples temperature, humidity, and CO₂ at 1 Hz, applies a moving-median filter,
accumulates readings in per-sensor circular buffers, and broadcasts a compact
statistical summary over BLE every 30 seconds.

**Version 1.0 — Mock (Simulated) Sensor Data, Non-RTOS, Host-compilable.**

---

## Features

- **1 Hz sampling** — all three sensor channels updated once per second
- **Moving-median filter** — window size 5, suppresses transient spikes
- **Circular buffer** — 30 samples per channel, overwrite-oldest policy
- **Statistics** — min, max, median, population std deviation per channel
- **BLE advertisement** — compact 31-byte packet every 30 seconds
- **Platform Abstraction Layer** — only `platform.c` needs to change on porting
- **Fully compilable on PC** — no hardware required to build and test
- **Mock sensor injection with deliberate spike** — demonstrates filter effect

---

## Module List

| File | Purpose |
|---|---|
| `Core/Inc/common.h` | Shared constants, enums, `stats_result_t`, `status_t` |
| `Core/Inc/platform.h` | PAL interface (tick, delay, log, BLE, mock data) |
| `Core/Inc/sensors.h` | Sensor read API |
| `Core/Inc/filter.h` | Moving-median filter API and state struct |
| `Core/Inc/buffer.h` | Circular buffer API and state struct |
| `Core/Inc/stats.h` | Statistics calculation API |
| `Core/Inc/ble_adv.h` | BLE payload builder and advertiser API |
| `Core/Inc/app.h` | Application layer API (`app_init`, `app_run`) |
| `Core/Src/platform.c` | PAL mock implementation (PRNG, clock, printf, BLE sim) |
| `Core/Src/sensors.c` | Sensor read layer with I2C integration comment points |
| `Core/Src/filter.c` | Median filter: ring-buffer + insertion sort on stack copy |
| `Core/Src/buffer.c` | Circular buffer: overwrite-oldest, no heap |
| `Core/Src/stats.c` | Two-pass statistics (min/max/median/std_dev) |
| `Core/Src/ble_adv.c` | BLE payload packer (float→int16, LE, 31-byte packet) |
| `Core/Src/app.c` | Main orchestrator: non-blocking timer loop |
| `Core/Src/main.c` | Entry point: calls `app_init()` and `app_run()` |

---

## How the System Works

```
Raw Sensor (mock/I2C)
       │ sensor_read()
       ▼
Moving-Median Filter  (window=5, insertion sort)
       │ filter_update()
       ▼
Circular Buffer  (capacity=30, overwrite-oldest)
       │ buffer_push()            ← runs every 1 second
       ▼
Statistics  (min/max/median/std_dev)
       │ stats_calculate()        ← runs every 30 seconds
       ▼
BLE Payload Builder  (float→int16, 31-byte packet)
       │ ble_adv_build_payload()
       ▼
BLE Advertisement  (real radio or stdout log)
         ble_adv_send_report()
```

The main loop uses `platform_get_tick_ms()` comparisons — no blocking delays —
so both the 1 Hz sample timer and the 30 s BLE timer co-exist without conflict.

---

## How to Build and Run

**Prerequisites:** GCC, GNU Make, standard C library (macOS/Linux)

```bash
# Build and run at full speed (first BLE report after ~30 seconds)
make && make run

# Build and run at 10× speed (first BLE report after ~3 seconds)
make fast

# Clean build artefacts
make clean
```

---

## How to Test

### Observe filter behaviour
In the log output, watch for lines where `raw` is ~40–50°C but `filtered`
stays near 25°C — this is the median filter suppressing an injected spike.

### Verify statistics
After 30 samples, the `[STAT]` log lines should show realistic ranges:
- Temperature: min≈20, max≈30, median≈25, std≈3
- Humidity: min≈35, max≈65, median≈50, std≈10
- CO₂: min≈400, max≈900, median≈650, std≈150

### Verify BLE payload
The `[BLE]` log block prints the full 31-byte hex dump and decoded statistics.
Confirm `g_payload[0] == 0xBD` and `g_payload[1] == 0x01`.

### Known-input statistics test (manual)
Push [10, 20, 30, 40, 50] via 5 calls to `buffer_push()`, then call
`stats_calculate()`. Expected: min=10, max=50, median=30, std_dev=14.14.

---

## Current Limitations

- All sensor values are simulated (PRNG). No real I2C bus or sensors used.
- No BLE radio — advertisement is simulated via `printf`.
- Timer uses host `clock()` — may not be 1 ms accurate under load.
- No persistent storage — buffer clears on power cycle.
- No error handling for I2C NACK or sensor timeout (not applicable in mock).
- Single-threaded — not thread-safe (suitable for non-RTOS bare-metal).

---

## Future Improvements

- **Real sensor integration:** Replace `platform_mock_sensor_value()` bodies in
  `sensors.c` with I2C read sequences for HDC1080 and SCD41.
- **BLE radio integration:** Implement `platform_ble_*` using the Nordic
  SoftDevice (nRF52840) or STM32WB BLE host API.
- **RTOS port:** Separate sensor sampling (producer task) and BLE reporting
  (consumer task) using FreeRTOS queues and mutexes.
- **NVM / flash logging:** Persist statistics across resets using EEPROM or
  internal flash.
- **Power optimisation:** Add `__WFI()` sleep between tick events for
  battery-powered operation.
- **OTA firmware update:** Add a BLE GATT service for over-the-air updates.

---

## Project Structure

```
ble-env-sensor-firmware/
├── Core/
│   ├── Inc/           (8 header files)
│   └── Src/           (8 source files)
├── docs/
│   ├── report.md      (full technical report)
│   ├── rtos_bonus.md  (FreeRTOS producer-consumer extension design)
│   ├── flowchart.txt  (draw.io-ready ASCII flowchart)
│   └── flowchart.svg  (rendered flowchart)
├── Makefile
├── README.md
└── references.txt
```
