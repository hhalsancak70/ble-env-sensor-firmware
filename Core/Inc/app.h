/**
 * @file    app.h
 * @brief   Application-Level API for the EnvSense firmware.
 *
 *          The app module is the top-level orchestrator.  It co-ordinates:
 *            - Sensor sampling (1 Hz)
 *            - Median filtering
 *            - Circular buffer storage
 *            - Statistics calculation (every 30 s)
 *            - BLE report transmission (every 30 s)
 *
 *          main.c calls only these two functions; every other module is an
 *          internal detail of app.c.
 */

#ifndef APP_H
#define APP_H

/* =========================================================================
 * API — called exclusively from main.c
 * ========================================================================= */

/**
 * @brief  One-time application initialisation.
 *
 *         Must be called once before app_run().  Initialises:
 *           - Platform peripherals (clock, UART, BLE)
 *           - Sensor hardware (or mock)
 *           - Per-sensor median filters
 *           - Per-sensor circular buffers
 *           - BLE advertisement subsystem
 *         Logs a start-up banner on completion.
 */
void app_init(void);

/**
 * @brief  Main application loop — never returns.
 *
 *         Implements the following state machine in an infinite loop:
 *
 *           Every 1 s (SAMPLE_PERIOD_MS):
 *             1. Read raw value from each sensor.
 *             2. Apply the moving-median filter.
 *             3. Push the filtered value into the sensor's circular buffer.
 *             4. Log the raw and filtered values.
 *
 *           Every 30 s (BLE_REPORT_PERIOD_MS):
 *             1. Calculate statistics for each sensor's buffer.
 *             2. Build the BLE advertisement payload.
 *             3. Transmit (or simulate) the BLE advertisement.
 *             4. Log the statistics summary.
 *
 *         Timing is managed with platform_get_tick_ms() comparisons (no
 *         blocking delay inside the loop body) — this keeps the architecture
 *         ready for a future RTOS port where tasks yield rather than sleep.
 */
void app_run(void);

#endif /* APP_H */
