# BLE Environmental Sensor Firmware

![Language](https://img.shields.io/badge/language-C11-blue)
![Platform](https://img.shields.io/badge/platform-bare--metal%20%7C%20host--compilable-lightgrey)
![License](https://img.shields.io/badge/license-MIT-green)
![Tests](https://img.shields.io/badge/tests-39%20passed-brightgreen)

A bare-metal C11 firmware prototype for a BLE-enabled environmental sensing device.  
The device samples **temperature**, **humidity**, and **CO₂** at 1 Hz, applies a **moving-median filter** to suppress transient noise, accumulates readings in per-sensor circular buffers, and broadcasts a compact **31-byte statistical summary** over BLE every 30 seconds.

The entire project compiles and runs on a **standard PC (macOS / Linux)** with no hardware required, using a mock sensor and BLE simulation layer. A **unit-test suite** (39 tests, 283 assertions) validates every pure-logic module.

---

## Architecture

```
Raw Sensor  (mock PRNG / real I2C)
       │  sensor_read()
       ▼
Moving-Median Filter   window = 5, insertion sort on stack copy
       │  filter_update()          ← 1 Hz
       ▼
Circular Buffer        capacity = 30 samples per channel, overwrite-oldest
       │  buffer_push()
       ▼
Statistics             min · max · median · population std-dev
       │  stats_calculate()        ← every 30 s
       ▼
BLE Payload Builder    float → int16 scaling, 31-byte LE packet
       │  ble_adv_build_payload()
       ▼
BLE Advertisement      real radio  or  stdout simulation
         ble_adv_send_report()
```

The main loop uses `platform_get_tick_ms()` comparisons — **no blocking delays** — keeping both the 1 Hz sample timer and the 30-second BLE timer coexisting without drift.

---

## Features

| Feature | Detail |
|---|---|
| 1 Hz sensor sampling | All three channels updated once per second |
| Moving-median filter | Window size 5 — immune to up to 2 outliers per window |
| Circular buffer | 30 samples per channel, overwrite-oldest (no heap) |
| Statistics | Min, max, median, population σ per channel |
| BLE advertisement | Compact 31-byte ADV_IND payload every 30 s |
| Platform Abstraction Layer | Only `platform.c` changes when porting to real hardware |
| Host-compilable | Builds and runs on macOS / Linux with GCC + Make |
| Unit tests | 39 tests across filter · buffer · stats · BLE payload modules |

---

## Sensor & Hardware Mapping

| Channel | Device | Manufacturer | I²C Address |
|---|---|---|---|
| Temperature | TMP117 | Texas Instruments | `0x48` |
| Humidity | SHT31 | Sensirion | `0x44` |
| CO₂ | SCD41 | Sensirion | `0x62` |

All three addresses are unique on the same bus. In the mock build, a PRNG replaces I²C reads; porting requires only the sensor bodies inside `sensors.c`.

---

## BLE Payload Layout (31 bytes)

```
Byte  0       Magic header  0xBD
Byte  1       Payload version  0x01
Bytes  2– 9   Temperature stats  [min, max, median, std_dev]  × 10  → int16_t LE
Bytes 10–17   Humidity stats     [min, max, median, std_dev]  × 10  → int16_t LE
Bytes 18–25   CO₂ stats          [min, max, median, std_dev]  × 1   → int16_t LE
Bytes 26–29   Timestamp (ms, uint32_t LE)
Byte 30       Reserved  0x00
```

Floats are scaled to `int16_t` before packing (×10 for °C and %RH, ×1 for ppm), fitting 12 statistics into 24 bytes and respecting the 31-byte ADV_IND payload limit.

---

## Quick Start

**Prerequisites:** GCC, GNU Make, standard C library (macOS / Linux)

```bash
# Clone
git clone https://github.com/hhalsancak70/ble-env-sensor-firmware.git
cd ble-env-sensor-firmware

# Build and run  (first BLE report after ~30 s)
make && make run

# Build and run at 10× speed  (first BLE report after ~3 s)
make fast

# Run the unit-test suite
make test

# Remove build artefacts
make clean
```

---

## Unit Tests

```
make test
```

```
========================================
  EnvSense Firmware — Unit Test Suite
========================================

[Filter  (filter.c)]
  test_filter_init_zeroes_state                             OK
  test_filter_spike_at_center_suppressed                    OK
  ...  (9 tests)

[Buffer  (buffer.c)]
  test_buffer_full_wrap_two_cycles                          OK
  test_buffer_overwrite_oldest_on_full                      OK
  ...  (10 tests)

[Stats   (stats.c)]
  test_stats_known_odd_dataset                              OK
  test_stats_does_not_modify_buffer                         OK
  ...  (10 tests)

[BLE Adv (ble_adv.c)]
  test_ble_adv_timestamp_little_endian                      OK
  test_ble_adv_full_stats_round_trip                        OK
  ...  (11 tests)

========================================
  RESULT: ALL 39 TESTS PASSED (283 assertions)
========================================
```

Tests are pure C11 with no external framework dependency. The platform layer is replaced by lightweight stubs so BLE payload bytes can be captured and verified directly.

---

## Project Structure

```
ble-env-sensor-firmware/
├── Core/
│   ├── Inc/
│   │   ├── common.h      Shared constants, enums, stats_result_t, status_t
│   │   ├── platform.h    PAL interface (tick, delay, log, BLE, mock data)
│   │   ├── sensors.h     Sensor read API
│   │   ├── filter.h      Moving-median filter API and state struct
│   │   ├── buffer.h      Circular buffer API and state struct
│   │   ├── stats.h       Statistics calculation API
│   │   ├── ble_adv.h     BLE payload builder and advertiser API
│   │   └── app.h         Application layer API
│   └── Src/
│       ├── platform.c    PAL mock (PRNG, CLOCK_MONOTONIC, printf, BLE sim)
│       ├── sensors.c     Sensor read layer with I²C integration stubs
│       ├── filter.c      Median filter — ring-buffer + insertion sort
│       ├── buffer.c      Circular buffer — overwrite-oldest, no heap
│       ├── stats.c       Two-pass statistics (min/max/median/std_dev)
│       ├── ble_adv.c     BLE payload packer (float→int16, LE encoding)
│       ├── app.c         Main orchestrator — non-blocking timer loop
│       └── main.c        Entry point
├── tests/
│   ├── test_framework.h  Minimal assert macros (no external dependency)
│   ├── test_stubs.h/c    Platform stubs + BLE payload capture helper
│   ├── test_filter.c     9 filter tests
│   ├── test_buffer.c     10 buffer tests
│   ├── test_stats.c      10 statistics tests
│   ├── test_ble_adv.c    11 BLE payload encoding tests
│   └── test_main.c       Test runner
├── Makefile
├── references.txt
└── README.md
```

---

## Design Decisions

**Why a median filter?**  
Environmental sensors occasionally emit spike readings from I²C noise or warm-up artefacts. A median filter is immune to up to `⌊N/2⌋` outliers per window — a mean filter would shift the output toward the spike.

**Why no heap?**  
All storage lives in `circular_buffer_t` and `filter_state_t` instances on the stack or in static memory. Heap allocation is avoided entirely, a hard requirement for safety-critical and resource-constrained embedded firmware.

**Why population std-dev (÷N, not ÷N−1)?**  
The buffer contains the complete population for the reporting period (all 30 filtered readings from the last 30 seconds), not a random sample from a larger unknown population. Bessel's correction does not apply.

**Why a Platform Abstraction Layer?**  
Every hardware- and OS-specific call is funnelled through `platform.h`. Porting to a real MCU (STM32, nRF52840) requires changing only `platform.c`.

---

## Roadmap

- [ ] Real I²C sensor integration (TMP117, SHT31, SCD41)
- [ ] BLE radio integration via Nordic SoftDevice or STM32WB BLE host API
- [ ] FreeRTOS port — producer/consumer task split with queue handoff
- [ ] NVM / internal flash logging for persistence across resets
- [ ] Low-power mode (`__WFI()` between tick events)
- [ ] BLE GATT service for OTA firmware update

---

## References

See [references.txt](references.txt) for datasheets, standards, and textbooks cited in the design.

---

## License

MIT — see [LICENSE](LICENSE) for details.
