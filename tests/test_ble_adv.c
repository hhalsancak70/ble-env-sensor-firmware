/**
 * @file  test_ble_adv.c
 * @brief Unit tests for the BLE advertisement module (ble_adv.c / ble_adv.h).
 *
 *  Because g_payload is a private static inside ble_adv.c, the tests call
 *  ble_adv_send_report() after ble_adv_build_payload() to trigger the
 *  platform_ble_update_payload() stub, which captures the bytes for inspection.
 *
 *  Payload layout under test (31 bytes total):
 *    [0]      Magic byte  (0xBD)
 *    [1]      Version     (0x01)
 *    [2..9]   Temperature stats  (4 × int16_t LE, ×10)
 *    [10..17] Humidity stats     (4 × int16_t LE, ×10)
 *    [18..25] CO₂ stats          (4 × int16_t LE, ×1)
 *    [26..29] Timestamp          (uint32_t LE)
 *    [30]     Reserved           (0x00)
 */

#include "test_framework.h"
#include "test_stubs.h"
#include "ble_adv.h"
#include "stats.h"
#include "common.h"

#include <stdint.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Helper: build a payload from given stats + timestamp and return the bytes.
 *         Calls ble_adv_send_report() to flush g_payload into the stub.
 * ---------------------------------------------------------------------- */
static const uint8_t *build_payload(const stats_result_t *t,
                                    const stats_result_t *h,
                                    const stats_result_t *c,
                                    uint32_t              timestamp)
{
    test_stub_set_tick(timestamp);
    ble_adv_build_payload(t, h, c, timestamp);
    ble_adv_send_report();
    return test_stub_get_payload();
}

/* Shortcut: zero-fill a stats_result_t. */
static stats_result_t zero_stats(void)
{
    stats_result_t s;
    memset(&s, 0, sizeof(s));
    return s;
}

/* -------------------------------------------------------------------------
 * Tests
 * ---------------------------------------------------------------------- */

TEST(test_ble_adv_magic_byte)
{
    stats_result_t z = zero_stats();
    const uint8_t *p = build_payload(&z, &z, &z, 0);
    ASSERT_EQ(p[0], 0xBDU);
}

TEST(test_ble_adv_version_byte)
{
    stats_result_t z = zero_stats();
    const uint8_t *p = build_payload(&z, &z, &z, 0);
    ASSERT_EQ(p[1], 0x01U);
}

TEST(test_ble_adv_reserved_byte_is_zero)
{
    stats_result_t z = zero_stats();
    const uint8_t *p = build_payload(&z, &z, &z, 0);
    ASSERT_EQ(p[30], 0x00U);
}

TEST(test_ble_adv_payload_length_is_31)
{
    stats_result_t z = zero_stats();
    build_payload(&z, &z, &z, 0);
    ASSERT_EQ(test_stub_get_payload_len(), BLE_PAYLOAD_SIZE);
    ASSERT_EQ(BLE_PAYLOAD_SIZE, 31U);
}

TEST(test_ble_adv_zero_stats_data_bytes_zero)
{
    /* With all-zero stats the data bytes 2-25 must all be 0x00. */
    stats_result_t z = zero_stats();
    const uint8_t *p = build_payload(&z, &z, &z, 0);
    for (int i = 2; i <= 25; i++) {
        ASSERT_EQ(p[i], 0x00U);
    }
}

TEST(test_ble_adv_temp_min_encoding)
{
    /* Temp min = 25.4 °C → ×10 = 254 = 0x00FE → LSB=0xFE, MSB=0x00. */
    stats_result_t t = zero_stats();
    t.min = 25.4f;
    stats_result_t z = zero_stats();

    const uint8_t *p = build_payload(&t, &z, &z, 0);
    ASSERT_EQ(p[2], 0xFEU); /* LSB of 254 */
    ASSERT_EQ(p[3], 0x00U); /* MSB of 254 */
}

TEST(test_ble_adv_temp_negative_encoding)
{
    /* Temp min = -5.0 °C → ×10 = -50 = 0xFFCE (int16_t two's complement)
     *   LSB = 0xCE, MSB = 0xFF. */
    stats_result_t t = zero_stats();
    t.min = -5.0f;
    stats_result_t z = zero_stats();

    const uint8_t *p = build_payload(&t, &z, &z, 0);
    ASSERT_EQ(p[2], 0xCEU);
    ASSERT_EQ(p[3], 0xFFU);
}

TEST(test_ble_adv_humidity_encoding)
{
    /* Humidity min = 50.0 % → ×10 = 500 = 0x01F4 → LSB=0xF4, MSB=0x01.
     * Humidity occupies bytes 10-17; min is at [10..11]. */
    stats_result_t h = zero_stats();
    h.min = 50.0f;
    stats_result_t z = zero_stats();

    const uint8_t *p = build_payload(&z, &h, &z, 0);
    ASSERT_EQ(p[10], 0xF4U);
    ASSERT_EQ(p[11], 0x01U);
}

TEST(test_ble_adv_co2_encoding)
{
    /* CO₂ min = 620 ppm → ×1 = 620 = 0x026C → LSB=0x6C, MSB=0x02.
     * CO₂ occupies bytes 18-25; min is at [18..19]. */
    stats_result_t c = zero_stats();
    c.min = 620.0f;
    stats_result_t z = zero_stats();

    const uint8_t *p = build_payload(&z, &z, &c, 0);
    ASSERT_EQ(p[18], 0x6CU);
    ASSERT_EQ(p[19], 0x02U);
}

TEST(test_ble_adv_timestamp_little_endian)
{
    /* Timestamp 0x12345678 must appear at bytes 26-29 in LSB-first order:
     *   [26]=0x78  [27]=0x56  [28]=0x34  [29]=0x12 */
    stats_result_t z = zero_stats();
    const uint8_t *p = build_payload(&z, &z, &z, 0x12345678UL);

    ASSERT_EQ(p[26], 0x78U);
    ASSERT_EQ(p[27], 0x56U);
    ASSERT_EQ(p[28], 0x34U);
    ASSERT_EQ(p[29], 0x12U);
}

TEST(test_ble_adv_full_stats_round_trip)
{
    /* Build a payload with known values and verify all fields decode
     * back to the correct scaled integers.
     *
     * Temperature: min=20.0, max=30.0, median=25.0, std_dev=3.0
     *   scaled ×10: 200, 300, 250, 30
     * Humidity:    min=40.0, max=60.0, median=50.0, std_dev=5.0
     *   scaled ×10: 400, 600, 500, 50
     * CO₂:         min=400.0, max=800.0, median=600.0, std_dev=100.0
     *   scaled ×1:  400, 800, 600, 100
     * Timestamp:   0xDEADBEEF
     */
    stats_result_t t = { .min=20.0f, .max=30.0f, .median=25.0f, .std_dev=3.0f };
    stats_result_t h = { .min=40.0f, .max=60.0f, .median=50.0f, .std_dev=5.0f };
    stats_result_t c = { .min=400.0f,.max=800.0f,.median=600.0f,.std_dev=100.0f};

    const uint8_t *p = build_payload(&t, &h, &c, 0xDEADBEEFUL);

    /* --- Header --- */
    ASSERT_EQ(p[0], 0xBDU);
    ASSERT_EQ(p[1], 0x01U);

    /* --- Temperature (bytes 2-9) --- */
    int16_t t_min = (int16_t)((uint16_t)p[2]  | ((uint16_t)p[3]  << 8));
    int16_t t_max = (int16_t)((uint16_t)p[4]  | ((uint16_t)p[5]  << 8));
    int16_t t_med = (int16_t)((uint16_t)p[6]  | ((uint16_t)p[7]  << 8));
    int16_t t_std = (int16_t)((uint16_t)p[8]  | ((uint16_t)p[9]  << 8));
    ASSERT_EQ(t_min, 200);
    ASSERT_EQ(t_max, 300);
    ASSERT_EQ(t_med, 250);
    ASSERT_EQ(t_std,  30);

    /* --- Humidity (bytes 10-17) --- */
    int16_t h_min = (int16_t)((uint16_t)p[10] | ((uint16_t)p[11] << 8));
    int16_t h_max = (int16_t)((uint16_t)p[12] | ((uint16_t)p[13] << 8));
    int16_t h_med = (int16_t)((uint16_t)p[14] | ((uint16_t)p[15] << 8));
    int16_t h_std = (int16_t)((uint16_t)p[16] | ((uint16_t)p[17] << 8));
    ASSERT_EQ(h_min, 400);
    ASSERT_EQ(h_max, 600);
    ASSERT_EQ(h_med, 500);
    ASSERT_EQ(h_std,  50);

    /* --- CO₂ (bytes 18-25) --- */
    int16_t c_min = (int16_t)((uint16_t)p[18] | ((uint16_t)p[19] << 8));
    int16_t c_max = (int16_t)((uint16_t)p[20] | ((uint16_t)p[21] << 8));
    int16_t c_med = (int16_t)((uint16_t)p[22] | ((uint16_t)p[23] << 8));
    int16_t c_std = (int16_t)((uint16_t)p[24] | ((uint16_t)p[25] << 8));
    ASSERT_EQ(c_min, 400);
    ASSERT_EQ(c_max, 800);
    ASSERT_EQ(c_med, 600);
    ASSERT_EQ(c_std, 100);

    /* --- Timestamp (bytes 26-29) --- */
    ASSERT_EQ(p[26], 0xEFU);
    ASSERT_EQ(p[27], 0xBEU);
    ASSERT_EQ(p[28], 0xADU);
    ASSERT_EQ(p[29], 0xDEU);

    /* --- Reserved --- */
    ASSERT_EQ(p[30], 0x00U);
}

/* -------------------------------------------------------------------------
 * Suite entry point — called from test_main.c
 * ---------------------------------------------------------------------- */
void suite_ble_adv(void)
{
    SUITE("BLE Adv (ble_adv.c)");
    ble_adv_init(); /* one-time module init */

    RUN(test_ble_adv_magic_byte);
    RUN(test_ble_adv_version_byte);
    RUN(test_ble_adv_reserved_byte_is_zero);
    RUN(test_ble_adv_payload_length_is_31);
    RUN(test_ble_adv_zero_stats_data_bytes_zero);
    RUN(test_ble_adv_temp_min_encoding);
    RUN(test_ble_adv_temp_negative_encoding);
    RUN(test_ble_adv_humidity_encoding);
    RUN(test_ble_adv_co2_encoding);
    RUN(test_ble_adv_timestamp_little_endian);
    RUN(test_ble_adv_full_stats_round_trip);
}
