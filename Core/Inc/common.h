/**
 * @file    common.h
 * @brief   Shared constants, enumerations, and data structures for the
 *          EnvSense Environmental Sensing Firmware.
 *
 *          This header is included by all modules. It defines the fundamental
 *          types and constants that form the backbone of the system:
 *            - System timing parameters (sample rate, BLE report interval)
 *            - Buffer and filter configuration
 *            - Sensor identifiers
 *            - Statistics result structure
 *
 *          Design rationale:
 *          Centralising constants and shared types avoids magic numbers,
 *          enables single-point reconfiguration, and keeps every module's
 *          interface self-documenting.
 */

#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>
#include <stddef.h>

/* =========================================================================
 * System Timing Parameters
 * ========================================================================= */

/** Sampling period in milliseconds (1 Hz → 1 sample per 1000 ms). */
#define SAMPLE_PERIOD_MS        1000U

/** BLE advertisement / report interval in milliseconds (30 seconds). */
#define BLE_REPORT_PERIOD_MS    30000U

/* =========================================================================
 * Sensor / Filter / Buffer Configuration
 * ========================================================================= */

/**
 * Moving-median filter window size.
 * A window of 5 is a good balance: enough to suppress transient spikes
 * without introducing excessive latency (~5 s at 1 Hz).
 */
#define FILTER_WINDOW_SIZE      5U

/**
 * Circular buffer capacity per sensor (samples).
 * At 1 Hz, 30 samples hold exactly one BLE report period of data.
 */
#define BUFFER_SIZE             30U

/** Total number of sensor channels managed by this firmware. */
#define NUM_SENSORS             3U

/* =========================================================================
 * Sensor Identifiers
 * ========================================================================= */

/**
 * @brief Enumeration of the three environmental sensors.
 *
 * Used as an index into per-sensor arrays (buffers, filters, etc.).
 * Keeping the values zero-based and contiguous allows direct array indexing.
 */
typedef enum {
    SENSOR_TEMPERATURE = 0, /**< Ambient temperature sensor (°C)       */
    SENSOR_HUMIDITY    = 1, /**< Relative humidity sensor (% RH)        */
    SENSOR_CO2         = 2  /**< CO₂ concentration sensor (ppm)         */
} sensor_t;

/* =========================================================================
 * Statistics Result Structure
 * ========================================================================= */

/**
 * @brief Result of statistical analysis performed on one sensor's circular
 *        buffer at each BLE report interval.
 *
 * All values are represented as floats.  When transmitted over BLE, the
 * ble_adv module scales them to fixed-point integers to avoid floating-point
 * overhead on the radio packet.
 *
 * Fields:
 *   min    – Minimum observed (filtered) value in the buffer window.
 *   max    – Maximum observed (filtered) value in the buffer window.
 *   median – Median of the buffered values (robust central-tendency measure).
 *   std_dev– Population standard deviation of the buffered values.
 */
typedef struct {
    float min;      /**< Minimum sample value in the buffer             */
    float max;      /**< Maximum sample value in the buffer             */
    float median;   /**< Median sample value in the buffer              */
    float std_dev;  /**< Population standard deviation of the buffer    */
} stats_result_t;

/* =========================================================================
 * Return / Status Codes
 * ========================================================================= */

/**
 * @brief Generic status codes used across modules.
 *
 * Returning a status code (rather than relying on output parameters alone)
 * makes error propagation explicit without requiring exceptions or errno.
 */
typedef enum {
    STATUS_OK    = 0,  /**< Operation completed successfully             */
    STATUS_ERROR = 1   /**< Operation failed (see logs for details)     */
} status_t;

#endif /* COMMON_H */
