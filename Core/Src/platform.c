/**
 * @file    platform.c
 * @brief   Platform Abstraction Layer (PAL) — Mock Implementation.
 *
 *          PURPOSE:
 *          This file contains the host-side (mock) implementation of all
 *          platform_* functions declared in platform.h.  It uses only
 *          ANSI C standard library calls (time.h, stdlib.h, stdio.h,
 *          stdarg.h) so that the firmware logic can be compiled, tested,
 *          and demonstrated on a regular PC without any microcontroller.
 *
 *          WHAT IS IMPLEMENTED HERE:
 *          1.  platform_init()               — seeds PRNG, prints banner
 *          2.  platform_get_tick_ms()        — monotonic ms counter via clock()
 *          3.  platform_delay_ms()           — busy-wait using clock()
 *          4.  platform_log()                — timestamped printf to stdout
 *          5.  platform_mock_sensor_value()  — PRNG-based realistic sensor data
 *          6.  platform_ble_init()           — simulated BLE stack start
 *          7.  platform_ble_update_payload() — simulated BLE payload write
 *          8.  platform_ble_advertise()      — simulated BLE advertisement
 *
 *          REAL HARDWARE NOTES:
 *          On an actual MCU (e.g., Nordic nRF52840 / STM32WB):
 *            - platform_get_tick_ms()  → read the HAL tick timer (e.g., HAL_GetTick())
 *            - platform_delay_ms()     → call HAL_Delay() or vTaskDelay()
 *            - platform_log()          → write to USART/LPUART via DMA or polling
 *            - BLE functions           → call the vendor BLE stack API
 *              (Nordic SoftDevice / STM32WB BLE host)
 *          The remainder of the firmware (sensors, filter, buffer, stats, app)
 *          does NOT need to change during porting.
 */

#include "platform.h"
#include "ble_adv.h"  /* for BLE_PAYLOAD_SIZE */

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <unistd.h>   /* usleep() for POSIX delay — remove on bare-metal */

/* =========================================================================
 * Internal state
 * ========================================================================= */

/*
 * Wall-clock start time captured at platform_init().
 * Using CLOCK_MONOTONIC instead of clock() because clock() measures CPU time,
 * not elapsed wall time — time spent in usleep() is not counted, which causes
 * the tick counter to stall and all timer comparisons to fail on macOS/Linux.
 */
static uint64_t g_start_ms;

/** Internal payload buffer used by BLE simulation. */
static uint8_t  g_ble_payload[BLE_PAYLOAD_SIZE];
static uint8_t  g_ble_payload_len = 0;

/* =========================================================================
 * System / Tick
 * ========================================================================= */

/**
 * @brief  Initialise the platform (mock version).
 *
 *         Seeds the PRNG with the current wall-clock time so that every run
 *         produces different mock values (prevents the test from always
 *         looking identical).  Captures the start clock for the tick counter.
 *
 *         REAL HARDWARE: replace with HAL_Init(), SystemClock_Config(), GPIO
 *         and peripheral initialisation calls.
 */
void platform_init(void)
{
    /* Seed the pseudo-random number generator for mock sensor data. */
    srand((unsigned int)time(NULL));

    /* Capture the wall-clock start time for the monotonic tick counter. */
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    g_start_ms = (uint64_t)ts.tv_sec * 1000ULL
               + (uint64_t)(ts.tv_nsec / 1000000ULL);

    /* Initialise the internal BLE payload buffer. */
    memset(g_ble_payload, 0, sizeof(g_ble_payload));

    platform_log("==============================================");
    platform_log(" Borda Environmental Sensing Firmware v1.0  ");
    platform_log(" Mode: MOCK DATA (no real hardware)         ");
    platform_log("==============================================");
}

/**
 * @brief  Return elapsed milliseconds since platform_init().
 *
 *         Uses CLOCK_MONOTONIC for accurate wall-clock elapsed time.
 *         clock() was not used because it measures CPU time — time spent in
 *         usleep() is excluded, causing the tick to stall on macOS/Linux.
 *
 *         REAL HARDWARE: return HAL_GetTick() (STM32) or k_uptime_get_32()
 *         (Zephyr) or similar vendor API.
 *
 * @return Elapsed wall-clock time in milliseconds (uint32_t, wraps at ~49 days).
 */
uint32_t platform_get_tick_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    uint64_t now_ms = (uint64_t)ts.tv_sec * 1000ULL
                    + (uint64_t)(ts.tv_nsec / 1000000ULL);
    return (uint32_t)(now_ms - g_start_ms);
}

/**
 * @brief  Blocking delay for the specified number of milliseconds.
 *
 *         Uses POSIX usleep() on the host.  In a real embedded system this
 *         would call HAL_Delay() (STM32) or vTaskDelay() (FreeRTOS), or be
 *         replaced by a non-blocking wait using the tick counter.
 *
 *         NOTE: In the mock version we shorten delays by a factor so that
 *         the demo runs faster.  The define MOCK_SPEED_FACTOR below can be
 *         set to 1 for real-time behaviour or >1 for accelerated testing.
 *
 * @param ms  Milliseconds to delay.
 */
void platform_delay_ms(uint32_t ms)
{
/*
 * REAL HARDWARE: Replace the block below with:
 *   HAL_Delay(ms);                 // STM32 HAL
 *   vTaskDelay(pdMS_TO_TICKS(ms)); // FreeRTOS
 *   k_msleep(ms);                  // Zephyr RTOS
 */
#ifdef MOCK_FAST_RUN
    /* In accelerated mode, delay is divided by 10 so the 30-second BLE
     * report fires every ~3 real seconds for quick demonstrations. */
    usleep((useconds_t)(ms * 100U));   /* ms/10, expressed in µs */
#else
    usleep((useconds_t)(ms * 1000U));  /* Full-speed: 1 ms = 1000 µs */
#endif
}

/* =========================================================================
 * Logging
 * ========================================================================= */

/**
 * @brief  Print a timestamped log message to stdout.
 *
 *         Format: [T=<tick_ms>] <message>\n
 *
 *         This function is variadic (mirrors printf) to allow the caller to
 *         format values inline:
 *           platform_log("[SENS] temp=%.2f", temp_val);
 *
 *         REAL HARDWARE: Replace printf with UART transmit function, e.g.:
 *           HAL_UART_Transmit(&huart2, (uint8_t*)buf, len, HAL_MAX_DELAY);
 *
 * @param fmt  printf-style format string.
 * @param ...  Variadic arguments.
 */
void platform_log(const char *fmt, ...)
{
    /* Print timestamp prefix */
    printf("[T=%06u] ", (unsigned int)platform_get_tick_ms());

    /* Forward variadic arguments to printf */
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);

    printf("\n");
    fflush(stdout);   /* Ensure output is visible immediately */
}

/* =========================================================================
 * Mock Sensor Data Generation
 * ========================================================================= */

/**
 * @brief  Generate a pseudo-random float within [min, max].
 *
 *         Helper function used only by platform_mock_sensor_value().
 *         (rand() % range) maps RAND_MAX values to the desired integer range;
 *         dividing by 10.0f gives one decimal place of resolution.
 */
static float rand_float_range(float min_val, float max_val)
{
    /* Scale rand() output to [0, 1) then map to [min_val, max_val]. */
    float scale = (float)rand() / (float)RAND_MAX;
    return min_val + scale * (max_val - min_val);
}

/**
 * @brief  Return a simulated sensor reading for the specified channel.
 *
 *         Ranges are chosen to match realistic indoor / urban sensor values:
 *           Temperature : 20.0 – 30.0 °C  (comfortable indoor range)
 *           Humidity    : 35.0 – 65.0 %   (healthy indoor RH range)
 *           CO₂         : 400  – 900  ppm (400 = outdoor baseline, 900 = busy room)
 *
 *         Occasional spike injection:
 *         Every ~20th call (5% probability) the temperature channel emits a
 *         spike outside the normal range to demonstrate that the median filter
 *         successfully suppresses it.  This is intentional test behaviour.
 *
 *         REAL HARDWARE: Replace this entire function with I2C read sequences.
 *         The function signature (sensor_t → float) stays the same.
 *
 * @param  sensor  Target channel.
 * @return         Simulated reading as float.
 */
float platform_mock_sensor_value(sensor_t sensor)
{
    switch (sensor)
    {
        case SENSOR_TEMPERATURE:
        {
            /* Inject an outlier spike ~5% of the time for filter testing. */
            if ((rand() % 20) == 0) {
                return rand_float_range(40.0f, 50.0f);  /* spike! */
            }
            return rand_float_range(20.0f, 30.0f);
        }

        case SENSOR_HUMIDITY:
            return rand_float_range(35.0f, 65.0f);

        case SENSOR_CO2:
            return rand_float_range(400.0f, 900.0f);

        default:
            /* Defensive default: unknown channel returns 0. */
            platform_log("[WARN] platform_mock_sensor_value: unknown sensor id=%d", (int)sensor);
            return 0.0f;
    }
}

/* =========================================================================
 * BLE Radio Abstraction — Mock Implementation
 * ========================================================================= */

/**
 * @brief  Simulate BLE subsystem initialisation.
 *
 *         REAL HARDWARE (e.g. Nordic nRF52840 with SoftDevice S140):
 *           nrf_sdh_enable_request();
 *           nrf_sdh_ble_default_cfg_set(APP_BLE_CONN_CFG_TAG, &ram_start);
 *           nrf_sdh_ble_enable(&ram_start);
 *           ble_gap_addr_t addr; sd_ble_gap_address_get(&addr);
 *           sd_ble_gap_adv_start(&adv_handle, APP_BLE_CONN_CFG_TAG);
 */
void platform_ble_init(void)
{
    platform_log("[BLE ] Subsystem initialised (MOCK — no radio present)");
    platform_log("[BLE ] Device name: Borda-EnvSensor");
    platform_log("[BLE ] ADV interval: %.1f s", (float)BLE_REPORT_PERIOD_MS / 1000.0f);
}

/**
 * @brief  Simulate writing an advertisement payload to the BLE controller.
 *
 *         Copies the caller-supplied bytes into the internal g_ble_payload
 *         buffer and logs the first few bytes in hex for easy verification.
 *
 *         REAL HARDWARE (Nordic SoftDevice):
 *           sd_ble_gap_adv_data_set(data, len, NULL, 0);
 *
 *         REAL HARDWARE (STM32WB / BLE host stack):
 *           aci_gap_set_discoverable(..., data, len);
 *
 * @param data  Payload bytes to copy.
 * @param len   Length in bytes (must be ≤ BLE_PAYLOAD_SIZE).
 */
void platform_ble_update_payload(const uint8_t *data, uint8_t len)
{
    if (len > BLE_PAYLOAD_SIZE) {
        platform_log("[BLE ] ERROR: payload length %u exceeds max %u", len, BLE_PAYLOAD_SIZE);
        return;
    }

    /* Store the payload locally (simulating DMA copy to radio controller). */
    memcpy(g_ble_payload, data, len);
    g_ble_payload_len = len;

    /* Log first 8 bytes in hex for quick sanity check. */
    platform_log("[BLE ] Payload updated (%u bytes). Header: %02X %02X %02X %02X %02X %02X %02X %02X ...",
                 (unsigned)len,
                 data[0], data[1], data[2], data[3],
                 data[4], data[5], data[6], data[7]);
}

/**
 * @brief  Simulate triggering a BLE advertisement event.
 *
 *         In the mock version this just logs a confirmation that the "radio"
 *         was asked to broadcast.  In a real implementation this calls the
 *         BLE stack advertisement start function.
 *
 *         REAL HARDWARE (Nordic SoftDevice):
 *           sd_ble_gap_adv_start(adv_handle, APP_BLE_CONN_CFG_TAG);
 */
void platform_ble_advertise(void)
{
    platform_log("[BLE ] *** Advertisement event fired. %u bytes on air (MOCK). ***",
                 (unsigned)g_ble_payload_len);
}
