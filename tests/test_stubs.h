/**
 * @file  test_stubs.h
 * @brief Declarations for stub control helpers used in BLE advertisement tests.
 *
 *        The real platform.c is excluded from the test build.  test_stubs.c
 *        provides lightweight replacements that:
 *          - Suppress all platform_log() output so test output stays clean.
 *          - Capture the last payload passed to platform_ble_update_payload().
 *          - Expose a controllable tick counter for timestamp tests.
 */

#pragma once
#include <stdint.h>
#include "ble_adv.h"   /* BLE_PAYLOAD_SIZE */

/**
 * @brief  Return a read-only pointer to the last captured BLE payload.
 *         Only valid after ble_adv_send_report() has been called at least once.
 */
const uint8_t *test_stub_get_payload(void);

/**
 * @brief  Return the number of bytes captured by the last
 *         platform_ble_update_payload() call.
 */
uint8_t test_stub_get_payload_len(void);

/**
 * @brief  Set the value returned by platform_get_tick_ms().
 */
void test_stub_set_tick(uint32_t tick_ms);

/**
 * @brief  Reset captured payload and tick to zero.
 */
void test_stub_reset(void);
