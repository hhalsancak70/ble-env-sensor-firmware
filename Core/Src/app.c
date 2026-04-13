/**
 * @file    app.c
 * @brief   Application Orchestration Layer — main firmware logic.
 *
 *          PURPOSE:
 *          app.c is the top-level coordinator for all firmware subsystems.
 *          It implements the two public functions declared in app.h:
 *            - app_init()  — one-time hardware and module initialisation
 *            - app_run()   — infinite main loop (never returns)
 *
 *          TIMING ARCHITECTURE:
 *          The loop is timing-driven using platform_get_tick_ms() comparisons.
 *          No blocking delays are used inside the main loop body.  This design:
 *            ① Prevents missed samples if a sensor read takes longer than
 *              expected (it will be skipped to the next window, not accumulated).
 *            ② Makes the code straightforward to migrate to an RTOS: the main
 *              loop body becomes a task, and platform_get_tick_ms() becomes
 *              the scheduler's tick source.
 *
 *          FLOW (per iteration):
 *            Every SAMPLE_PERIOD_MS (1000 ms):
 *              1. Read raw value from each sensor.
 *              2. Apply moving-median filter.
 *              3. Push filtered value into the sensor's circular buffer.
 *              4. Log raw + filtered values.
 *
 *            Every BLE_REPORT_PERIOD_MS (30000 ms):
 *              1. Calculate min/max/median/std_dev for each sensor's buffer.
 *              2. Build the BLE advertisement payload.
 *              3. Send the BLE advertisement packet.
 *              4. Log the statistics summary.
 *
 *          INTERNAL HELPERS:
 *            app_sample_all_sensors() — handles one full sample cycle
 *            app_send_ble_report()    — handles statistics + BLE transmission
 */

#include "app.h"
#include "platform.h"
#include "sensors.h"
#include "filter.h"
#include "buffer.h"
#include "stats.h"
#include "ble_adv.h"
#include "common.h"

/* =========================================================================
 * Module-private state
 * ========================================================================= */

/** Per-sensor median filter state. One instance per sensor channel. */
static filter_state_t g_filters[NUM_SENSORS];

/** Per-sensor circular buffers for filtered readings. */
static circular_buffer_t g_buffers[NUM_SENSORS];

/**
 * Human-readable names for each sensor — used in log messages.
 * Index must match sensor_t enum values.
 */
static const char *const SENSOR_NAMES[NUM_SENSORS] = {
    "TEMP",  /* SENSOR_TEMPERATURE (0) */
    "HUM ",  /* SENSOR_HUMIDITY    (1) */
    "CO2 "   /* SENSOR_CO2         (2) */
};

/* =========================================================================
 * Internal Helper: app_sample_all_sensors()
 * ========================================================================= */

/**
 * @brief  Perform one complete sample cycle for all three sensor channels.
 *
 *         For each channel:
 *           1. Call sensor_read() to get the raw (mock or real) value.
 *           2. Pass the raw value through filter_update() to get the
 *              median-filtered output.
 *           3. Push the filtered value into the channel's circular buffer.
 *           4. Log both the raw and filtered values for observability.
 *
 *         This function is called once per SAMPLE_PERIOD_MS (every 1 second).
 */
static void app_sample_all_sensors(void)
{
    for (uint8_t s = 0; s < NUM_SENSORS; s++)
    {
        /* Step 1: Read raw sensor value (mock or I2C). */
        float raw = sensor_read((sensor_t)s);

        /* Step 2: Apply median filter to suppress transient outliers. */
        float filtered = filter_update(&g_filters[s], raw);

        /* Step 3: Store the filtered value in the circular buffer. */
        buffer_push(&g_buffers[s], filtered);

        /* Step 4: Log both values so the filter effect is visible in output. */
        platform_log("[SAMP] [%s] raw=%.2f  filtered=%.2f  buf_count=%u",
                     SENSOR_NAMES[s],
                     raw,
                     filtered,
                     (unsigned)buffer_count(&g_buffers[s]));
    }
}

/* =========================================================================
 * Internal Helper: app_send_ble_report()
 * ========================================================================= */

/**
 * @brief  Calculate statistics for all sensors and send the BLE report.
 *
 *         For each sensor channel:
 *           1. Call stats_calculate() on the circular buffer.
 *           2. Log the calculated statistics.
 *
 *         Then:
 *           3. Build the BLE payload containing all three channels' stats.
 *           4. Call ble_adv_send_report() to transmit (or simulate) the packet.
 *
 *         This function is called once per BLE_REPORT_PERIOD_MS (every 30 seconds).
 */
static void app_send_ble_report(void)
{
    stats_result_t results[NUM_SENSORS];

    platform_log("[BLE ] ============ BLE REPORT CYCLE BEGIN ============");

    /* Calculate and log statistics for each sensor. */
    for (uint8_t s = 0; s < NUM_SENSORS; s++)
    {
        status_t status = stats_calculate(&g_buffers[s], &results[s]);

        if (status != STATUS_OK) {
            /* This should not happen after 30 samples, but handle defensively. */
            platform_log("[STAT] [%s] WARNING: buffer empty — skipping stats.",
                         SENSOR_NAMES[s]);
        } else {
            platform_log("[STAT] [%s] min=%.2f  max=%.2f  median=%.2f  std=%.2f  (n=%u)",
                         SENSOR_NAMES[s],
                         results[s].min,
                         results[s].max,
                         results[s].median,
                         results[s].std_dev,
                         (unsigned)buffer_count(&g_buffers[s]));
        }
    }

    /* Build the 31-byte BLE advertisement payload. */
    uint32_t now = platform_get_tick_ms();
    ble_adv_build_payload(&results[SENSOR_TEMPERATURE],
                          &results[SENSOR_HUMIDITY],
                          &results[SENSOR_CO2],
                          now);

    /* Transmit (or simulate) the BLE advertisement. */
    ble_adv_send_report();

    platform_log("[BLE ] ============ BLE REPORT CYCLE END ==============");
}

/* =========================================================================
 * app_init
 * ========================================================================= */

/**
 * @brief  One-time initialisation of all firmware subsystems.
 *
 *         Execution order:
 *           1. platform_init() — clocks, UART/log channel, PRNG seed
 *           2. sensors_init()  — I2C bus and sensor power-on (or mock detection)
 *           3. filter_init()   — reset all three per-sensor median filters
 *           4. buffer_init()   — reset all three per-sensor circular buffers
 *           5. ble_adv_init()  — initialise BLE subsystem and clear payload buffer
 *           6. Log start-up banner
 *
 *         Must complete before app_run() is called.
 */
void app_init(void)
{
    /* 1. Platform hardware initialisation (first — enables logging). */
    platform_init();

    /* 2. Sensor hardware initialisation. */
    sensors_init();

    /* 3. Median filter initialisation for each sensor channel. */
    for (uint8_t s = 0; s < NUM_SENSORS; s++) {
        filter_init(&g_filters[s]);
    }
    platform_log("[APP ] Median filters initialised (window=%u).", FILTER_WINDOW_SIZE);

    /* 4. Circular buffer initialisation for each sensor channel. */
    for (uint8_t s = 0; s < NUM_SENSORS; s++) {
        buffer_init(&g_buffers[s]);
    }
    platform_log("[APP ] Circular buffers initialised (capacity=%u).", BUFFER_SIZE);

    /* 5. BLE advertisement module initialisation. */
    ble_adv_init();

    /* 6. Start-up complete banner. */
    platform_log("[APP ] --------------------------------------------------");
    platform_log("[APP ] Firmware initialisation complete.");
    platform_log("[APP ] Sample period   : %u ms (%.1f Hz)",
                 SAMPLE_PERIOD_MS, 1000.0f / SAMPLE_PERIOD_MS);
    platform_log("[APP ] BLE report period: %u ms (%.0f s)",
                 BLE_REPORT_PERIOD_MS, (float)BLE_REPORT_PERIOD_MS / 1000.0f);
    platform_log("[APP ] Filter window   : %u samples", FILTER_WINDOW_SIZE);
    platform_log("[APP ] Buffer capacity : %u samples", BUFFER_SIZE);
    platform_log("[APP ] --------------------------------------------------");
    platform_log("[APP ] Entering main loop...");
}

/* =========================================================================
 * app_run
 * ========================================================================= */

/**
 * @brief  Main application loop — never returns.
 *
 *         Timing model:
 *         ─────────────
 *         Two "last_*" timestamps are compared against the current tick
 *         on each iteration:
 *
 *           if (now - last_sample_time >= SAMPLE_PERIOD_MS)  → sample
 *           if (now - last_ble_time    >= BLE_REPORT_PERIOD_MS) → BLE report
 *
 *         This is a standard bare-metal non-blocking timer pattern.  It is
 *         immune to drift because we compare absolute timestamps rather than
 *         resetting a counter — if an iteration takes slightly longer than
 *         expected, the next event fires as close to the correct time as
 *         possible without accumulating error.
 *
 *         Tick counter initialisation:
 *         Setting last_sample_time = now - SAMPLE_PERIOD_MS and
 *         last_ble_time = now - BLE_REPORT_PERIOD_MS causes the very first
 *         sample and BLE report to fire immediately (at loop entry), which
 *         is the most intuitive start-up behaviour — no silent 1-second or
 *         30-second wait before the first action.
 *
 *         Loop iteration:
 *         ─────────────
 *         The loop body calls platform_delay_ms(1) per iteration to yield CPU
 *         time on the host simulator (avoiding 100% CPU burn).  On a real MCU
 *         with a hardware scheduler or WFI instruction, this would be replaced
 *         by a low-power sleep / WFI or removed entirely.
 */
void app_run(void)
{
    uint32_t now;
    uint32_t last_sample_time;
    uint32_t last_ble_time;

    now = platform_get_tick_ms();

    /*
     * last_sample_time is set back by one period so the first sample fires
     * immediately when the loop begins — the device starts collecting data
     * as soon as it powers up.
     */
    last_sample_time = now - SAMPLE_PERIOD_MS;

    /*
     * last_ble_time is set to NOW (not back by one period) so the first BLE
     * advertisement is sent only after a full BLE_REPORT_PERIOD_MS (30 s)
     * has elapsed.  This ensures the buffer contains at least 30 filtered
     * samples before any statistical summary is transmitted.
     *
     * Advertising with only 1 sample (as happened before) would produce
     * std_dev = 0 and a meaningless packet.  The requirement states a 30-second
     * report interval, and we honour that from the very first cycle.
     */
    last_ble_time = now;

    /* -----------------------------------------------------------------------
     * MAIN LOOP — runs forever on the device.
     * ----------------------------------------------------------------------- */
    while (1)
    {
        now = platform_get_tick_ms();

        /* ===========================================================
         * SAMPLE EVENT: fire every SAMPLE_PERIOD_MS (1000 ms = 1 Hz)
         * =========================================================== */
        if ((now - last_sample_time) >= SAMPLE_PERIOD_MS)
        {
            last_sample_time = now;  /* Reset sample timer anchor. */
            app_sample_all_sensors();
        }

        /* ===========================================================
         * BLE REPORT EVENT: fire every BLE_REPORT_PERIOD_MS (30 000 ms)
         * =========================================================== */
        if ((now - last_ble_time) >= BLE_REPORT_PERIOD_MS)
        {
            last_ble_time = now;  /* Reset BLE report timer anchor. */
            app_send_ble_report();
        }

        /*
         * REAL HARDWARE note:
         * On a bare-metal system insert __WFI() here (Wait For Interrupt)
         * to enter low-power mode between timer events.  The SysTick IRQ will
         * wake the MCU at the next millisecond boundary.
         *
         * On the host simulator, a 1 ms sleep prevents 100% CPU usage.
         */
        platform_delay_ms(1U);
    }
}
