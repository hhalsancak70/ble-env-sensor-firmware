/**
 * @file    platform.h
 * @brief   Platform Abstraction Layer (PAL) for the EnvSense firmware.
 *
 *          All hardware- and OS-specific calls are funnelled through this
 *          interface, keeping every other module fully portable.
 *
 *          In the mock (first) version every function is implemented in
 *          software using standard C.  When porting to real hardware,
 *          only platform.c needs to change.
 *
 *          Abstracted subsystems:
 *            - System initialisation
 *            - Monotonic millisecond tick counter
 *            - Blocking millisecond delay
 *            - Logging / debug UART output
 *            - Mock sensor value generation
 *            - BLE radio initialisation, payload update, and advertisement
 */

#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdint.h>
#include "common.h"

/* =========================================================================
 * System / Tick
 * ========================================================================= */

/**
 * @brief  Initialise all platform peripherals.
 *
 *         On real hardware this configures clocks, GPIO, UART, I2C, and the
 *         BLE stack.  In the mock version it seeds the PRNG and prints a
 *         banner.
 */
void platform_init(void);

/**
 * @brief  Return the current system tick in milliseconds.
 *
 *         Must be monotonically non-decreasing.  On bare-metal targets this
 *         is typically the SysTick counter; in the mock it uses clock().
 *
 * @return Elapsed milliseconds since platform_init() was called.
 */
uint32_t platform_get_tick_ms(void);

/**
 * @brief  Block for the specified number of milliseconds.
 *
 * @param ms  Duration to block (milliseconds).
 */
void platform_delay_ms(uint32_t ms);

/* =========================================================================
 * Logging
 * ========================================================================= */

/**
 * @brief  Emit a formatted log message.
 *
 *         On real hardware this writes to the debug UART.  In the mock
 *         version it writes to stdout using printf().
 *
 *         Usage mirrors printf(): platform_log("[APP] tick=%u\n", tick);
 *
 * @param fmt  printf-style format string.
 * @param ...  Variadic arguments.
 */
void platform_log(const char *fmt, ...);

/* =========================================================================
 * Mock Sensor Data Generation
 * ========================================================================= */

/**
 * @brief  Return a simulated sensor reading for the given sensor channel.
 *
 *         Generates pseudo-random values within realistic physical ranges:
 *           - Temperature : 20.0 – 30.0 °C
 *           - Humidity    : 35.0 – 65.0 % RH
 *           - CO₂         : 400  – 900  ppm
 *
 *         When integrating real hardware, this function is replaced by actual
 *         I2C read calls; the rest of the firmware remains unchanged.
 *
 * @param  sensor  Which sensor channel to simulate.
 * @return         Simulated reading as a float.
 */
float platform_mock_sensor_value(sensor_t sensor);

/* =========================================================================
 * BLE Radio Abstraction
 * ========================================================================= */

/**
 * @brief  Initialise the BLE subsystem.
 *
 *         On real hardware this boots the BLE stack, sets the device name,
 *         and configures advertisement parameters.  In the mock version it
 *         prints an initialisation banner.
 */
void platform_ble_init(void);

/**
 * @brief  Write a new advertisement payload to the BLE controller.
 *
 *         The payload is a raw byte array whose layout is defined by the
 *         ble_adv module.  On real hardware this calls the vendor BLE API
 *         (e.g., sd_ble_gap_adv_data_set() on Nordic SoftDevice).
 *
 * @param data  Pointer to the payload bytes.
 * @param len   Length of the payload in bytes.
 */
void platform_ble_update_payload(const uint8_t *data, uint8_t len);

/**
 * @brief  Start (or re-trigger) BLE advertisement with the current payload.
 *
 *         On real hardware this calls the BLE stack's advertisement start
 *         function.  In the mock version it logs the simulated transmission.
 */
void platform_ble_advertise(void);

#endif /* PLATFORM_H */
