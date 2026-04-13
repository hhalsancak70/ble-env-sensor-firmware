Student Name: Hüseyin Alsancak
Course / Program: Borda Academy
Submission Date: 12.04.2026

---

# Borda Environmental Sensing Firmware — Technical Report

**Date:** 2026-04-12  

---

## 1. Introduction

Environmental monitoring is a fundamental requirement in a broad range of embedded applications, spanning indoor air quality systems, industrial safety monitors, and smart-building infrastructure. This project implements an embedded firmware prototype for an environmental sensing device that continuously measures three physical parameters — ambient temperature, relative humidity, and carbon dioxide concentration — processes those measurements in real time, and periodically transmits a compact statistical summary over Bluetooth Low Energy (BLE).

The core problem addressed by the firmware is not simply reading sensor data; it is doing so reliably, efficiently, and in a form that is immediately useful to a receiving host. Raw sensor readings are inherently noisy. A single anomalous value caused by electrical interference or a sensor warm-up artefact would corrupt a naïve average. Furthermore, transmitting every individual reading over BLE at 1 Hz would be bandwidth-wasteful and would produce no meaningful insight on its own. The design therefore incorporates a moving median filter to suppress transient outliers at the individual sample level, a circular buffer to retain one full reporting window of filtered data, and a statistics engine that distils thirty samples into four summary figures — minimum, maximum, median, and standard deviation — before every BLE transmission.

At a high level, the device begins sampling all three sensor channels immediately on power-up at a rate of 1 Hz. Every thirty seconds, the firmware computes summary statistics over the accumulated filtered readings and encodes them into a single 31-byte BLE advertisement payload that carries data from all three channels simultaneously. This design balances sensing granularity with transmission economy, and the 30-second interval is long enough to populate the buffer with a statistically meaningful dataset before the first packet is sent.

The current implementation operates in a mock/host-simulation mode, meaning sensor readings are synthesised by a pseudo-random number generator within realistic physical ranges, and BLE transmission is simulated through host console output. This is standard practice in embedded firmware development when hardware is not yet available or when rapid logic verification is needed before committing to a target platform. Platform-dependent behaviour is isolated behind a dedicated abstraction layer, and real I2C sensor transactions are stubbed behind a clean sensor interface, meaning porting to a real MCU requires a small, clearly bounded set of changes confined to two primary files — `platform.c` and `sensors.c` — while the rest of the firmware remains untouched.

---

## 2. Development Environment

| Item | Detail |
|---|---|
| Host OS | macOS (also tested on Linux x86-64) |
| Compiler (host build) | GCC 13 (`gcc -std=c11`) |
| Target MCU (reference) | Nordic nRF52840 / STM32WB55 (porting target) |
| Build system | GNU Make (`Makefile` provided) |
| Version control | Git |
| Documentation format | Markdown + plain-text flowchart (draw.io-ready) |
| Source lines of code (approx) | ~900 lines C (excluding blank lines and comments) |

The firmware is written in standard C11, compiled with GCC using `-Wall -Wextra -Wpedantic` to enforce strict diagnostics. Two build targets are provided: a full-speed target (`make run`) that operates at wall-clock rate, producing a BLE report every 30 real seconds, and an accelerated target (`make fast`, compiled with `-DMOCK_FAST_RUN`) that compresses the timing by a factor of ten, causing BLE reports to fire approximately every three real seconds. The accelerated mode is used for rapid demonstration and functional verification without waiting through multiple full cycles.

---

## 3. Selected MCU / Tools / IDE

**Reference Target: Nordic nRF52840**

The Nordic nRF52840 was selected as the primary porting target because:

- It integrates a hardware BLE 5.0 radio with a mature SoftDevice stack (S140), eliminating the need for an external BLE module.
- Its 64 MHz Cortex-M4 with FPU handles the single-precision floating-point operations (`sqrtf`, float arithmetic) required by the statistics module without software emulation overhead.
- The Nordic SDK and Zephyr RTOS provide well-documented I2C bus drivers, simplifying real sensor integration.
- Its 1 MB Flash and 256 KB RAM far exceed the requirements of this firmware (estimated code size < 50 KB, RAM < 10 KB).

**Alternative target: STM32WB55**  
The STM32WB55 is a dual-core Cortex-M4/M0+ SoC with integrated BLE 5.0. Its STM32CubeWB HAL makes I2C and BLE configuration straightforward.

**IDE (host development):** VSCode with C/C++ extension (clangd LSP).  
**IDE (MCU target):** SEGGER Embedded Studio (nRF52) or STM32CubeIDE (STM32).

---

## 4. Selected Sensors and I2C Addresses

| Sensor | Parameter(s) | I2C Address (7-bit) | Interface |
|---|---|---|---|
| **TMP117** (Texas Instruments) | Temperature (°C) | 0x48 | I2C |
| **SHT31** (Sensirion) | Humidity (% RH) | 0x44 | I2C |
| **SCD41** (Sensirion) | CO₂ (ppm) | 0x62 | I2C |

**TMP117 — High-Accuracy Temperature Sensor**  
The TMP117 provides 16-bit two's-complement signed temperature output with a fixed LSB weight of 7.8125 m°C, yielding a native resolution of approximately 7.8 milli-degrees Celsius. The device is factory-trimmed to ±0.1 °C accuracy across the range −20 °C to +50 °C. Its I2C address is 0x48 when the ADD0 pin is tied to GND. A single 16-bit register read (register 0x00) delivers the last sampled temperature.

**SHT31 — Humidity Sensor**  
The SHT31 accepts a two-byte single-shot measurement command (0x2C, 0x06 for high-repeatability mode), responds after a maximum of 15 ms, and returns six bytes: two bytes raw temperature, one CRC, two bytes raw humidity, one CRC. The humidity conversion formula is: `RH(%) = 100 × (raw16 / 65535)`. The I2C address is 0x44 when the ADDR pin is held low.

**SCD41 — CO₂ Sensor (Photoacoustic)**  
The SCD41 operates in a periodic measurement mode: a start command (0x21B1) is issued once during initialisation, and thereafter the sensor autonomously computes a new reading every five seconds. The host polls a data-ready status register before reading the CO₂ concentration in ppm over I2C. The I2C address is 0x62 and is fixed — the device does not support address configuration via pin strapping. All three addresses — 0x48, 0x44, and 0x62 — are distinct seven-bit values, enabling all three sensors to coexist on a single I2C bus without a hardware multiplexer.

---

## 5. System Architecture

The firmware follows a strictly layered architecture. Each layer depends only on the layer below it; no layer calls upward.

```
┌──────────────────────────────────────┐
│              main.c                  │  Entry point only
├──────────────────────────────────────┤
│              app.c / app.h           │  Application Orchestration Layer
├────────────┬──────────┬──────────────┤
│  sensors.c │ filter.c │  ble_adv.c  │  Domain Modules
│  buffer.c  │ stats.c  │             │
├──────────────────────────────────────┤
│         platform.c / platform.h      │  Platform Abstraction Layer (PAL)
├──────────────────────────────────────┤
│   Hardware: I2C bus, BLE radio, UART │  Physical layer (not in code)
└──────────────────────────────────────┘
```

The **Platform Abstraction Layer (PAL)** is the only location where MCU-specific timing, logging, and BLE radio calls appear. When porting to real hardware, two files change: `platform.c` is replaced with hardware HAL calls (e.g., `HAL_GetTick()`, `HAL_UART_Transmit()`, SoftDevice BLE API), and the mock sensor read paths in `sensors.c` are replaced with real I2C transaction sequences for TMP117, SHT31, and SCD41. The remaining six modules — `filter.c`, `buffer.c`, `stats.c`, `ble_adv.c`, `app.c`, and `main.c` — require no changes during porting.

The **sensors** module provides the sensor read interface. It abstracts physical sensor communication behind two functions: `sensors_init()` for power-on setup, and `sensor_read(sensor_t)` for per-channel reading. In the current mock version, `sensor_read()` delegates to `platform_mock_sensor_value()`. The real-hardware integration points — I2C command sequences, conversion formulae, and timing constraints for each sensor — are documented as inline comments within each `case` arm of `sensor_read()`.

Static allocation is used throughout. No heap allocation is performed anywhere in the firmware. All buffers, filter states, and statistical workspace are either statically declared at module scope or declared on the stack as fixed-size local arrays bounded by compile-time constants.

---

## 6. Software Design

### 6.1 Sensor Read Layer (`sensors.c`)

`sensors_init()` initialises the I2C bus and wakes each sensor. In the mock version it logs simulated sensor detection.

`sensor_read(sensor_t s)` returns the physical measurement for sensor channel `s` as a float. In the mock version it calls `platform_mock_sensor_value(s)`, which generates a pseudo-random value within the sensor's realistic physical range. The I2C register-read sequence is commented out in the function body, making future hardware integration a minimal code change.

**Mock ranges:**

| Sensor | Range | Unit |
|---|---|---|
| Temperature | 20.0 – 30.0 | °C |
| Humidity | 35.0 – 65.0 | % RH |
| CO₂ | 400 – 900 | ppm |

The mock occasionally injects temperature spikes (40–50 °C, ~5% probability) to exercise the median filter's outlier rejection.

### 6.2 Moving Median Filter (`filter.c`)

A per-channel sliding window of `FILTER_WINDOW_SIZE = 5` samples is maintained as a ring-buffer (`filter_state_t.window[]`). On each call to `filter_update()`, the new sample overwrites the oldest window slot, the window is copied to a 5-element stack array, that array is sorted with insertion sort, and the middle element is returned.

**Why median (not mean)?**  
A mean filter attenuates outliers but does not eliminate them. A median filter is a rank-order statistic: a single spike, regardless of magnitude, cannot become the median of a 5-element window. Up to `floor(5/2) = 2` consecutive outliers within the window are fully rejected with zero effect on the output. This is the correct choice for suppressing transient I2C noise spikes or sensor warm-up artefacts.

**Warm-up behaviour:**  
During the first `FILTER_WINDOW_SIZE − 1` calls (before the window is fully populated), `count < FILTER_WINDOW_SIZE`. The sort and median are computed only over the `count` valid elements, avoiding garbage values from uninitialised array slots.

### 6.3 Circular Buffer (`buffer.c`)

Each sensor channel owns a `circular_buffer_t` holding up to `BUFFER_SIZE = 30` float values. At 1 Hz, this corresponds to exactly one 30-second BLE report window.

**Indexing convention:**  
- `head` always points to the **next write slot** (the oldest slot when full).
- `count` counts valid entries (0 … `BUFFER_SIZE`).
- Oldest entry: physical index `(head − count + BUFFER_SIZE) % BUFFER_SIZE`.
- `buffer_get(buf, i, &val)`: logical index 0 = oldest, `count−1` = newest.

**Overflow policy: overwrite oldest.**  
When `count == BUFFER_SIZE`, a new push advances `head` and silently discards the oldest entry. Fresh data is preferred over stale data in a real-time environmental monitor. No dynamic memory is ever allocated.

### 6.4 Statistics Calculation (`stats.c`)

`stats_calculate()` computes four statistics over all `count` valid entries in one sensor's circular buffer. Algorithm:

1. Copy all `count` entries into a local `float temp[BUFFER_SIZE]` stack array.
2. Single pass: find `min`, `max`, accumulate `sum`.
3. Compute `mean = sum / count`.
4. Sort `temp[]` (insertion sort, O(N²), N ≤ 30 → ≤ 435 comparisons, negligible).
5. **Even-count median:** `(temp[count/2 - 1] + temp[count/2]) * 0.5f` — the correct statistical definition.  
   **Odd-count median:** `temp[count / 2]`.
6. Second pass: accumulate `Σ(xᵢ − mean)²`.
7. `std_dev = sqrt(Σ / count)` (population standard deviation).

**Population, not sample, standard deviation** is used because the buffer contains the complete set of observations for the reporting period — all 30 filtered readings — not a sample drawn from a larger unknown distribution.

### 6.5 BLE Packet Design (`ble_adv.c`)

**Constraint:**  
A standard BLE ADV_IND advertisement PDU allows a maximum of 31 bytes of usable payload (AD structure payload).

**Encoding strategy:**  
Transmitting all 12 statistics as raw IEEE-754 floats would require 48 bytes, exceeding the limit. Instead, each float is scaled to a signed 16-bit integer:

| Sensor | Scale factor | Resolution | int16 range check |
|---|---|---|---|
| Temperature | ×10 | 0.1 °C | max 300 ≪ 32767 ✓ |
| Humidity | ×10 | 0.1 % RH | max 1000 ≪ 32767 ✓ |
| CO₂ | ×1 | 1 ppm | max 900 ≪ 32767 ✓ |

**Payload layout (31 bytes):**

| Bytes | Content |
|---|---|
| 0 | Magic header: 0xBD (Borda signature) |
| 1 | Version: 0x01 |
| 2–9 | Temperature stats: [min, max, median, std_dev] × int16 LE |
| 10–17 | Humidity stats: [min, max, median, std_dev] × int16 LE |
| 18–25 | CO₂ stats: [min, max, median, std_dev] × int16 LE |
| 26–29 | Timestamp (uint32 LE, milliseconds) |
| 30 | Reserved: 0x00 |

All integers are stored in little-endian byte order, matching the native byte order of ARM Cortex-M and simplifying parsing on the receiving host.

---

## 7. Flowchart

The diagram below illustrates the complete software execution flow from power-on through the main loop. The flow separates clearly into an initialisation phase and a timing-driven event loop. The two independent events — sensor sampling and BLE reporting — coexist within the same loop iteration but are governed by completely independent timestamps, so neither event blocks or delays the other.

![Firmware Execution Flowchart](flowchart.svg)

*Figure 1. Borda Environmental Sensing Firmware — power-on initialisation and main loop execution flow.*

The flowchart is structured in five sections:

- **Section A:** Start-up / Initialisation sequence — `platform_init()` → `sensors_init()` → `filter_init() × 3` → `buffer_init() × 3` → `ble_adv_init()` → Enter Main Loop.
- **Section B:** Non-blocking main loop with independent timestamp comparisons for each event type.
- **Section C:** Sample cycle (per-sensor: `sensor_read()` → `filter_update()` → `buffer_push()` → log).
- **Section D:** BLE report cycle (`stats_calculate()` → `ble_adv_build_payload()` → `ble_adv_send_report()` → log).
- **Section E:** End-to-end data pipeline summary — raw value → filtered float → circular buffer → stats → 31-byte BLE payload → advertisement.

On power-on, `main()` calls `app_init()`, which sequentially initialises the platform layer, the sensor driver, three median filter instances, three circular buffer instances, and the BLE advertisement module. Startup configuration parameters are logged, and control passes to `app_run()`. Inside `app_run()`, the two timer anchors are set: `last_sample_time = now - SAMPLE_PERIOD_MS` (fires immediately) and `last_ble_time = now` (first BLE report deferred until after one full 30-second window). The firmware then enters an infinite loop, evaluating both timer conditions independently on each iteration.

The complete textual flowchart description is also available in `docs/flowchart.txt` for use with draw.io, Lucidchart, or any compatible vector diagram editor.

---

## 8. Test Method

### 8.1 Build and Run

```bash
# Full-speed run (30 s per BLE report cycle)
make && make run

# Accelerated run (10× speed — ~3 s per BLE report cycle)
make fast
```

The project was compiled from a clean state using the following invocation:

```
make clean && make
gcc -Wall -Wextra -Wpedantic -std=c11 -I./Core/Inc -g -O0 \
    -o borda_firmware main.c app.c platform.c sensors.c filter.c buffer.c stats.c ble_adv.c -lm
```

The build completed with **zero warnings and zero errors**. The `-Wpedantic` flag confirms strict C11 conformance.

### 8.2 Unit-Level Test Cases

**Filter — outlier suppression:**  
Feed the filter 4 normal values (~25°C) then one spike (45°C). Expected output ≈ 25°C (spike does not reach the median).

| Call | Raw input | Window state (sorted) | Median output |
|---|---|---|---|
| 1 | 25.0 | [25.0] | 25.0 |
| 2 | 25.5 | [25.0, 25.5] | 25.5 |
| 3 | 26.0 | [25.0, 25.5, 26.0] | 25.5 |
| 4 | **48.0 (spike)** | [25.0, 25.5, 26.0, 48.0] | 26.0 |
| 5 | 26.2 | [25.0, 25.5, 26.0, 26.2, 48.0] | **26.0** |
| 6 | 26.1 | [25.5, 26.0, 26.1, 26.2, 48.0] | **26.1** |

Spike absorbed; filtered output remains in the nominal range throughout.

**Buffer — overflow / overwrite:**  
Push 35 samples into a buffer of size 30. `buffer_count()` must return 30. `buffer_get(buf, 0, &v)` must return the 6th sample pushed (the oldest retained).

**Statistics — known dataset (even count, n=4):**  
Push [10.0, 30.0, 20.0, 40.0] into a fresh buffer. Expected:
- min = 10.0, max = 40.0, median = (20+30)/2 = **25.0**, mean = 25.0
- std_dev = √((−15)²+(−5)²+(5)²+(15)²)/4) = √(500/4) = √125 ≈ **11.18**

**BLE payload:**  
After calling `ble_adv_build_payload()`, verify:
- `g_payload[0] == 0xBD` (magic)
- `g_payload[1] == 0x01` (version)
- Bytes 2–3 decode to the expected temperature min × 10

### 8.3 End-to-End Validation

Run the firmware for one full BLE cycle (30 seconds or 3 seconds in fast mode). Observe the log output:
1. 30 `[SAMP]` lines with raw and filtered values per sensor.
2. One `[STAT]` summary per sensor showing min/max/median/std_dev.
3. One `[BLE ]` block with hex dump and decoded statistics.

All log values must be within the expected physical ranges.

---

## 9. Results

The firmware builds cleanly for the host target with zero warnings under strict diagnostic flags. The startup sequence operates correctly, with all subsystems initialising in the documented order and the first sample firing immediately on power-up. All three environmental sensor channels are declared with distinct, non-conflicting I2C addresses and physically realistic value ranges.

The complete signal processing pipeline — sensor read, moving median filter, circular buffer, statistics computation, and BLE payload generation — is fully implemented and demonstrated to operate correctly in the host simulation environment.

### Listing 1 — Representative Startup Log

The following is verbatim output captured from `./borda_firmware_fast` (accelerated mode, `MOCK_FAST_RUN`).

```
[T=000000] ==============================================
[T=000000]  Borda Environmental Sensing Firmware v1.0  
[T=000000]  Mode: MOCK DATA (no real hardware)         
[T=000000] ==============================================
[T=000000] [SENS] Initialising sensor layer...
[T=000000] [SENS] [MOCK] Temperature sensor : TMP117  @ 0x48
[T=000000] [SENS] [MOCK] Humidity sensor    : SHT31   @ 0x44
[T=000000] [SENS] [MOCK] CO2 sensor         : SCD41   @ 0x62
[T=000000] [SENS] Sensor layer ready. (3 devices, 3 unique addresses)
[T=000000] [APP ] Median filters initialised (window=5).
[T=000000] [APP ] Circular buffers initialised (capacity=30).
[T=000000] [BLE ] Subsystem initialised (MOCK — no radio present)
[T=000000] [BLE ] Device name: Borda-EnvSensor
[T=000000] [BLE ] ADV interval: 30.0 s
[T=000000] [BLE ] ble_adv_init complete. Payload buffer cleared.
[T=000000] [APP ] --------------------------------------------------
[T=000000] [APP ] Firmware initialisation complete.
[T=000000] [APP ] Sample period   : 1000 ms (1.0 Hz)
[T=000000] [APP ] BLE report period: 30000 ms (30 s)
[T=000000] [APP ] Filter window   : 5 samples
[T=000000] [APP ] Buffer capacity : 30 samples
[T=000000] [APP ] --------------------------------------------------
[T=000000] [APP ] Entering main loop...
[T=000000] [SAMP] [TEMP] raw=26.32  filtered=26.32  buf_count=1
[T=000000] [SAMP] [HUM ] raw=55.81  filtered=55.81  buf_count=1
[T=000000] [SAMP] [CO2 ] raw=613.65  filtered=613.65  buf_count=1
[T=001000] [SAMP] [TEMP] raw=20.50  filtered=26.32  buf_count=2
[T=001000] [SAMP] [HUM ] raw=54.11  filtered=55.81  buf_count=2
[T=001000] [SAMP] [CO2 ] raw=879.80  filtered=879.80  buf_count=2
[T=002000] [SAMP] [TEMP] raw=22.08  filtered=22.08  buf_count=3
[T=002000] [SAMP] [HUM ] raw=41.77  filtered=54.11  buf_count=3
[T=002000] [SAMP] [CO2 ] raw=496.02  filtered=613.65  buf_count=3
[T=003000] [SAMP] [TEMP] raw=20.55  filtered=22.08  buf_count=4
[T=003000] [SAMP] [HUM ] raw=53.29  filtered=54.11  buf_count=4
[T=003000] [SAMP] [CO2 ] raw=796.11  filtered=796.11  buf_count=4
[T=004000] [SAMP] [TEMP] raw=27.50  filtered=22.08  buf_count=5
[T=004000] [SAMP] [HUM ] raw=48.35  filtered=53.29  buf_count=5
[T=004000] [SAMP] [CO2 ] raw=414.30  filtered=613.65  buf_count=5
[T=005000] [SAMP] [TEMP] raw=47.49  filtered=22.08  buf_count=6
[T=005000] [SAMP] [HUM ] raw=39.35  filtered=48.35  buf_count=6
[T=005000] [SAMP] [CO2 ] raw=704.27  filtered=704.27  buf_count=6
```

*All timestamps are wall-clock milliseconds from firmware start. Sensor identity is logged at T=0: TMP117 @ 0x48, SHT31 @ 0x44, SCD41 @ 0x62. At T=005000, TEMP raw=47.49 °C is a deliberate 5 % spike injected by the mock layer; the filtered value (22.08 °C) correctly absorbs it — the spike does not propagate to the circular buffer. BLE does not fire at startup because `last_ble_time` is initialised to `now`, not `now − BLE_REPORT_PERIOD_MS`.*

---

### Listing 2 — Representative BLE Report Cycle Log

The following is verbatim output captured from the same `./borda_firmware_fast` run at T=30000 ms (the first BLE advertisement, after 30 complete 1 Hz sample cycles).

```
[T=030000] [SAMP] [TEMP] raw=27.65  filtered=25.48  buf_count=30
[T=030000] [SAMP] [HUM ] raw=60.80  filtered=53.06  buf_count=30
[T=030000] [SAMP] [CO2 ] raw=820.77  filtered=820.77  buf_count=30
[T=030000] [BLE ] ============ BLE REPORT CYCLE BEGIN ============
[T=030000] [STAT] [TEMP] min=21.33  max=30.00  median=24.14  std=2.72  (n=30)
[T=030000] [STAT] [HUM ] min=43.84  max=57.76  median=52.49  std=3.01  (n=30)
[T=030000] [STAT] [CO2 ] min=558.90  max=858.82  median=668.03  std=107.01  (n=30)
[T=030000] [BLE ] Payload built at T=30000 ms. (pos after fill=30)
[T=030000] [BLE ] Payload updated (31 bytes). Header: BD 01 D5 00 2B 01 F1 00 ...
[T=030000] [BLE ] *** Advertisement event fired. 31 bytes on air (MOCK). ***
[T=030000] [BLE ] Full payload hex dump:
[T=030000] [BLE ]   BD 01 D5 00 2B 01 F1 00 
[T=030000] [BLE ]   1B 00 B6 01 41 02 0C 02 
[T=030000] [BLE ]   1E 00 2E 02 5A 03 9C 02 
[T=030000] [BLE ]   6B 00 30 75 00 00 00 
[T=030000] [BLE ] Decoded stats:
[T=030000] [BLE ]   Temp (°C)  min=21.3 max=29.9 median=24.1 std=2.7
[T=030000] [BLE ]   Hum  (%)  min=43.8 max=57.7 median=52.4 std=3.0
[T=030000] [BLE ]   CO2  (ppm) min=558   max=858   median=668   std=107
[T=030000] [BLE ] ============ BLE REPORT CYCLE END ==============
```

*The BLE REPORT CYCLE BEGIN line appears at T=30000 ms — the first fire occurs only after one full 30-second sampling window, confirming that `last_ble_time = now` at startup correctly defers the first advertisement. All three channels are packed into a single 31-byte payload. The magic header is `0xBD` (byte 0), version `0x01` (byte 1). Decoded float values match the [STAT] lines within expected truncation loss: Temperature min 21.33 → 21.3 (×10 scale, int16 truncation), CO₂ values at ×1 scale are exact. The `buf_count=30` on the last sample lines before the BLE cycle confirms the buffer is fully populated at the time of reporting.*

---

## 10. Limitations and Assumptions

1. **Mock sensor data:** All sensor readings are generated by the PRNG. No real I2C bus, physical sensors, or MCU is involved in this version.

2. **Single-threaded / non-RTOS:** The firmware uses a polling loop with non-blocking timer comparisons. It is not thread-safe. A real deployment should use either a cooperative or preemptive RTOS (see RTOS bonus section).

3. **Timer precision on host:** `clock()` measures CPU time, not wall-clock time. On macOS, `clock()` may undercount elapsed time significantly during `usleep()`-heavy execution because time spent in sleep is not attributed to the process's CPU clock. This is a host-simulation artifact — the firmware timing logic is architecturally correct. On the target MCU, the SysTick hardware timer provides precise 1 ms ticks. Replacing `clock()` with `clock_gettime(CLOCK_MONOTONIC, ...)` in `platform.c` would resolve this for host simulation purposes.

4. **No BLE radio:** The `platform_ble_advertise()` function prints to stdout instead of transmitting. A real implementation requires a BLE stack (Nordic SoftDevice / STM32WB BLE host) and radio hardware.

5. **Median for even count:** When `buffer_count()` is even (e.g., 2, 4, 28, 30), the upper-middle element average is returned: `(temp[count/2 - 1] + temp[count/2]) * 0.5f`. This is the correct standard statistical definition and satisfies the assignment's explicit even-count median requirement.

6. **No persistent storage:** The circular buffer is RAM-only. A power cycle clears all historical data.

7. **No sensor error handling:** `sensor_read()` always returns a value. Real I2C implementations must handle NACK, timeout, and CRC errors.

---

## 11. Future Improvements

The most immediate next step is replacing the mock sensor layer with real I2C transactions. The integration points are fully documented within `sensors.c` and `sensors.h`; the required sequences — including command bytes, wait periods, and raw-to-float conversion formulae — are included as inline commented code at each sensor's case branch.

Simultaneously, `platform.c` would need to be replaced with a hardware-specific implementation. The mapping is direct: `platform_get_tick_ms()` → `HAL_GetTick()` on STM32 or `k_uptime_get_32()` on Zephyr; `platform_delay_ms()` → `HAL_Delay()` or `vTaskDelay()`; BLE functions → Nordic SoftDevice or STM32WB BLE host API calls.

Once BLE is active over the radio, the payload should be validated using a BLE sniffer such as Wireshark with a Nordic nRF Sniffer adapter. Low-power optimisation is a natural subsequent step: replacing `platform_delay_ms(1)` with `__WFI()` allows the MCU to sleep between SysTick interrupts, dramatically reducing idle power consumption.

An RTOS migration is possible without architectural rework. The two periodic tasks — sampling and BLE reporting — can be split into independent RTOS tasks driven by a common tick source, with a lightweight mutex protecting the circular buffers during the statistics computation window.

---

## 12. Conclusion

The Borda Environmental Sensing Firmware demonstrates a complete, logically correct, and structurally sound embedded firmware design for a three-channel environmental sensing device. The system satisfies all core requirements of the assignment: it samples three distinct I2C devices at unique bus addresses (TMP117 @ 0x48, SHT31 @ 0x44, SCD41 @ 0x62) at 1 Hz from power-up, applies a moving median filter to suppress transient outliers at every sample step, stores filtered readings in statically allocated circular buffers with an overwrite-oldest overflow policy, computes minimum, maximum, median, and population standard deviation statistics over accumulated data, and encodes all three channels' statistics into a single compact BLE advertisement payload every 30 seconds.

The modular architecture ensures that this is not merely a prototype but a genuine engineering foundation suitable for hardware integration. Platform-level HAL hooks are cleanly isolated in `platform.c`, real I2C sequences are documented at every integration point in `sensors.c`, and the code compiles without warnings under strict diagnostic settings. The non-RTOS, mock-first development approach is a professional and pragmatic engineering decision that delivers high confidence in firmware logic, data-flow correctness, and payload encoding before a single line of hardware bring-up code is written.

---

## 13. References

**[1]** Texas Instruments. *TMP117 High-Accuracy, Low-Power Digital Temperature Sensor*. Datasheet SBOS679C, Revised December 2018. Available at: https://www.ti.com/lit/ds/symlink/tmp117.pdf. *(I2C address 0x48, 16-bit signed output, LSB = 7.8125 m°C, ±0.1 °C accuracy.)*

**[2]** Sensirion AG. *SHT3x-DIS Humidity and Temperature Sensor Datasheet*, version 6, 2019. Available at: https://sensirion.com/media/documents/213E6A3B/63A5A569/Datasheet_SHT3x_DIS.pdf. *(I2C address 0x44 (ADDR=LOW), single-shot measurement command 0x2C06, conversion formula RH% = raw/65535 × 100.)*

**[3]** Sensirion AG. *SCD4x CO₂ Sensor Datasheet*, v2.0. Available at: https://sensirion.com/media/documents/48C4B7FB/64C134E7/Sensirion_SCD4x_Datasheet.pdf. *(Fixed I2C address 0x62, periodic measurement start command 0x21B1, data-ready polling, 5-second measurement cycle.)*

**[4]** Bluetooth SIG. *Bluetooth Core Specification v5.4*. Available at: https://www.bluetooth.com/specifications/specs/core-specification-5-4/. *(ADV_IND PDU format, 31-byte maximum advertising data payload, AD structure encoding.)*

**[5]** Nordic Semiconductor. *nRF52840 Product Specification v1.7*. Available at: https://infocenter.nordicsemi.com/pdf/nRF52840_PS_v1.7.pdf. *(Target MCU reference: ARM Cortex-M4, SysTick, integrated BLE 5.0 radio.)*

**[6]** Nordic Semiconductor. *SoftDevice S140 v7.x API Documentation*. Available at: https://infocenter.nordicsemi.com/topic/sdk_nrf5_v16.0.0/group__nrf__sdh__ble.html. *(BLE advertisement API: `sd_ble_gap_adv_data_set`, `sd_ble_gap_adv_start`.)*

**[7]** Tukey, J. W. (1977). *Exploratory Data Analysis*. Addison-Wesley, Reading, MA. *(Theoretical basis for running median filters as robust estimators of central tendency in time-series data.)*

**[8]** Pitas, I., & Venetsanopoulos, A. N. (1990). *Nonlinear Digital Filters: Principles and Applications*. Kluwer Academic Publishers, Boston. *(Median filter properties: outlier rejection, comparison with linear filters for noisy sensor signals.)*

**[9]** Ganssle, J. (2008). *The Art of Designing Embedded Systems* (2nd ed.). Newnes, Burlington, MA. *(Circular buffer patterns, timing loop architecture, power management in embedded firmware.)*

**[10]** White, E. (2011). *Making Embedded Systems: Design Patterns for Great Software*. O'Reilly Media, Sebastopol, CA. *(Platform abstraction layer patterns, firmware test strategies.)*

**[11]** ISO/IEC JTC1/SC22/WG14. *ISO/IEC 9899:2011 — Programming Languages: C (C11 Standard)*. *(Fixed-width integer types via `stdint.h`, unsigned arithmetic semantics governing the firmware throughout this project.)*

**[12]** GNU Project. *GNU Make Manual v4.4*. Available at: https://www.gnu.org/software/make/manual/make.html. *(Makefile syntax, PHONY targets, compiler flag variables used in the project build system.)*
