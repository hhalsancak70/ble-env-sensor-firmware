/**
 * @file    sensors.h
 * @brief   Sensor Read Layer API for the EnvSense firmware.
 *
 *          Provides a uniform interface for reading the three environmental
 *          sensors (temperature, humidity, CO₂) regardless of whether real
 *          I2C hardware or mock data is used.
 *
 *          THREE DISTINCT SENSORS WITH UNIQUE I2C ADDRESSES:
 *          ──────────────────────────────────────────────────
 *          The assignment requires three different I2C devices, each with a
 *          unique address.  The selected sensors are:
 *
 *            Sensor      | Device  | Manufacturer | 7-bit I2C Address
 *            ────────────┼─────────┼──────────────┼──────────────────
 *            Temperature | TMP117  | Texas Instr. | 0x48 (ADD0=GND)
 *            Humidity    | SHT31   | Sensirion    | 0x44 (ADDR=LOW)
 *            CO₂         | SCD41   | Sensirion    | 0x62 (fixed)
 *
 *          All three addresses are unique and non-conflicting on the same
 *          I2C bus.  Each device serves exactly one physical parameter,
 *          making the mapping clean, interview-defensible, and easy to port.
 *
 *          REAL HARDWARE INTEGRATION NOTES:
 *          - TMP117  : 16-bit signed integer register, LSB = 7.8125 m°C
 *                      T(°C) = raw16 × 0.0078125
 *          - SHT31   : 16-bit raw → RH(%) = (raw / 65535) × 100
 *          - SCD41   : periodic measurement mode, poll data-ready before read
 * ========================================================================= */

#ifndef SENSORS_H
#define SENSORS_H

#include "common.h"

/** TMP117 high-accuracy temperature sensor (Texas Instruments). */
#define SENSOR_TMP117_ADDR    0x48U  /**< TMP117 I2C address (ADD0 pin → GND) */

/** SHT31 humidity and temperature sensor (Sensirion). */
#define SENSOR_SHT31_ADDR     0x44U  /**< SHT31 I2C address (ADDR pin  → LOW) */

/** SCD41 CO₂ + temperature + humidity sensor (Sensirion). */
#define SENSOR_SCD41_ADDR     0x62U  /**< SCD41 I2C address (fixed, per spec) */

/* =========================================================================
 * API
 * ========================================================================= */

/**
 * @brief  Initialise all sensor hardware.
 *
 *         On a real target this opens the I2C bus, resets each sensor, and
 *         waits for the power-on startup time.  In the mock version it logs
 *         the simulated IDs and returns immediately.
 */
void sensors_init(void);

/**
 * @brief  Read the current value from the specified sensor.
 *
 *         In the mock version this delegates to platform_mock_sensor_value().
 *         In the real version, replace the body with:
 *           1. Send I2C start + sensor address (write mode)
 *           2. Send the measurement trigger command byte
 *           3. Wait for conversion (sensor-specific delay)
 *           4. Send I2C start + sensor address (read mode)
 *           5. Read raw bytes and apply the datasheet conversion formula
 *           6. Return the converted float value
 *
 * @param  sensor  Target sensor channel (SENSOR_TEMPERATURE, _HUMIDITY, _CO2).
 * @return         Sensor reading as a float in the sensor's natural unit.
 */
float sensor_read(sensor_t sensor);

#endif /* SENSORS_H */
