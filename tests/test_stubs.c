/**
 * @file  test_stubs.c
 * @brief Stub implementations of platform.h functions for the test build.
 *
 *        None of the real hardware or OS calls are made here.  Logging is
 *        suppressed entirely so test output remains readable.  The BLE payload
 *        update function captures its argument so BLE tests can inspect bytes.
 */

#include "platform.h"
#include "test_stubs.h"

#include <stdarg.h>
#include <string.h>
#include <stdint.h>

/* -------------------------------------------------------------------------
 * Internal stub state
 * ---------------------------------------------------------------------- */

static uint8_t  s_payload[BLE_PAYLOAD_SIZE];
static uint8_t  s_payload_len = 0;
static uint32_t s_tick_ms     = 0;

/* -------------------------------------------------------------------------
 * Stub control helpers (called from test code)
 * ---------------------------------------------------------------------- */

const uint8_t *test_stub_get_payload(void)      { return s_payload; }
uint8_t        test_stub_get_payload_len(void)  { return s_payload_len; }
void           test_stub_set_tick(uint32_t t)   { s_tick_ms = t; }

void test_stub_reset(void)
{
    memset(s_payload, 0, sizeof(s_payload));
    s_payload_len = 0;
    s_tick_ms     = 0;
}

/* -------------------------------------------------------------------------
 * platform.h stub implementations
 * ---------------------------------------------------------------------- */

void platform_init(void) {}

uint32_t platform_get_tick_ms(void) { return s_tick_ms; }

void platform_delay_ms(uint32_t ms) { (void)ms; }

/* Suppress all log output during tests. */
void platform_log(const char *fmt, ...)
{
    (void)fmt;
    va_list args;
    va_start(args, fmt);
    va_end(args);
}

float platform_mock_sensor_value(sensor_t sensor)
{
    (void)sensor;
    return 0.0f;
}

void platform_ble_init(void) {}

void platform_ble_update_payload(const uint8_t *data, uint8_t len)
{
    uint8_t copy_len = (len < BLE_PAYLOAD_SIZE) ? len : BLE_PAYLOAD_SIZE;
    memcpy(s_payload, data, copy_len);
    s_payload_len = copy_len;
}

void platform_ble_advertise(void) {}
