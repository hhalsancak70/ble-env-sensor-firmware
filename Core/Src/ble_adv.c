/**
 * @file    ble_adv.c
 * @brief   BLE Advertisement Payload Builder and Sender.
 *
 *          PURPOSE:
 *          Builds a compact 31-byte binary payload encoding the statistical
 *          summary (min, max, median, std_dev) for all three sensor channels,
 *          then passes it to the platform layer for transmission.
 *
 *          PAYLOAD LAYOUT (31 bytes):
 *          ┌────────┬──────────┬──────────────────────────────────────────────┬─────────────────────┬──────────┐
 *          │ Byte 0 │ Byte 1   │ Bytes 2–25                                   │ Bytes 26–29         │ Byte 30  │
 *          │ MAGIC  │ VERSION  │ Sensor statistics (3 sensors × 4 × int16_t) │ Timestamp (uint32)  │ Reserved │
 *          └────────┴──────────┴──────────────────────────────────────────────┴─────────────────────┴──────────┘
 *
 *          Statistics region detail (bytes 2–25):
 *            Bytes  2– 9 : Temperature  [min16, max16, median16, std_dev16]  (×10, 0.1°C res.)
 *            Bytes 10–17 : Humidity     [min16, max16, median16, std_dev16]  (×10, 0.1% RH res.)
 *            Bytes 18–25 : CO₂          [min16, max16, median16, std_dev16]  (×1,  1 ppm res.)
 *
 *          Each int16_t is stored in little-endian byte order (LSB first),
 *          matching the native byte order of most ARM Cortex-M MCUs and
 *          simplifying decoder logic on the receiving host.
 *
 *          FLOAT → INT16 ENCODING:
 *          Transmitting raw IEEE-754 floats (4 bytes each) across a BLE ADV
 *          packet would consume 48 bytes for 12 values — exceeding the 31-byte
 *          limit.  Instead we scale and truncate to int16_t:
 *            - Temperature/Humidity: value × 10 → resolution 0.1 unit
 *            - CO₂:                  value × 1  → resolution 1 ppm
 *          The receiver reverses the scaling.  int16_t range (−32768 … +32767)
 *          safely covers all expected physical values after scaling.
 */

#include "ble_adv.h"
#include "platform.h"

#include <stdio.h>    /* snprintf */
#include <string.h>   /* memset  */
#include <stdint.h>

/* =========================================================================
 * Internal state
 * ========================================================================= */

/** Internal buffer holding the most recently built advertisement payload. */
static uint8_t g_payload[BLE_PAYLOAD_SIZE];

/* =========================================================================
 * Internal Helper: Pack int16_t into two consecutive bytes (little-endian)
 * ========================================================================= */

/**
 * @brief  Write a signed 16-bit integer into a byte array at offset 'pos'
 *         in little-endian order (LSB at pos, MSB at pos+1).
 *
 * @param  buf  Destination byte array.
 * @param  pos  Starting byte offset.
 * @param  val  Signed 16-bit value to pack.
 * @return      Next available byte offset (pos + 2).
 */
static uint8_t pack_int16(uint8_t *buf, uint8_t pos, int16_t val)
{
    buf[pos]     = (uint8_t)(val & 0xFF);          /* LSB */
    buf[pos + 1] = (uint8_t)((val >> 8) & 0xFF);  /* MSB */
    return (uint8_t)(pos + 2U);
}

/* =========================================================================
 * Internal Helper: Pack uint32_t into four consecutive bytes (little-endian)
 * ========================================================================= */

/**
 * @brief  Write an unsigned 32-bit integer into the byte array at 'pos'.
 *
 * @param  buf  Destination byte array.
 * @param  pos  Starting byte offset.
 * @param  val  32-bit value to pack.
 * @return      Next available byte offset (pos + 4).
 */
static uint8_t pack_uint32(uint8_t *buf, uint8_t pos, uint32_t val)
{
    buf[pos]     = (uint8_t)(val & 0xFF);
    buf[pos + 1] = (uint8_t)((val >>  8) & 0xFF);
    buf[pos + 2] = (uint8_t)((val >> 16) & 0xFF);
    buf[pos + 3] = (uint8_t)((val >> 24) & 0xFF);
    return (uint8_t)(pos + 4U);
}

/* =========================================================================
 * Internal Helper: Pack one sensor's stats_result_t (4 × int16_t)
 * ========================================================================= */

/**
 * @brief  Scale and pack all four statistics from a stats_result_t into the
 *         payload buffer starting at 'pos'.
 *
 * @param  buf    Destination byte array.
 * @param  pos    Starting offset in buf.
 * @param  stats  Pointer to the statistics result to encode.
 * @param  scale  Integer scale factor to apply before float→int16 conversion.
 * @return        Next available byte offset (pos + 8).
 */
static uint8_t pack_stats(uint8_t *buf, uint8_t pos,
                           const stats_result_t *stats, int scale)
{
    /* Scale each float to int16_t.
     * (int16_t) cast truncates toward zero — acceptable precision loss. */
    int16_t i_min    = (int16_t)(stats->min     * (float)scale);
    int16_t i_max    = (int16_t)(stats->max     * (float)scale);
    int16_t i_median = (int16_t)(stats->median  * (float)scale);
    int16_t i_std    = (int16_t)(stats->std_dev * (float)scale);

    pos = pack_int16(buf, pos, i_min);
    pos = pack_int16(buf, pos, i_max);
    pos = pack_int16(buf, pos, i_median);
    pos = pack_int16(buf, pos, i_std);

    return pos;
}

/* =========================================================================
 * ble_adv_init
 * ========================================================================= */

/**
 * @brief  Initialise the BLE advertisement module.
 *
 *         Clears the internal payload buffer to all zeros, then calls
 *         platform_ble_init() to initialise the radio subsystem.
 */
void ble_adv_init(void)
{
    memset(g_payload, 0, sizeof(g_payload));
    platform_ble_init();
    platform_log("[BLE ] ble_adv_init complete. Payload buffer cleared.");
}

/* =========================================================================
 * ble_adv_build_payload
 * ========================================================================= */

/**
 * @brief  Construct the 31-byte advertisement payload from sensor statistics.
 *
 *         Layout (see file header for the full table):
 *           [0]     MAGIC     = 0xBD
 *           [1]     VERSION   = 0x01
 *           [2..9]  Temp stats  (4 × int16 LE, scale ×10)
 *           [10..17] Hum stats  (4 × int16 LE, scale ×10)
 *           [18..25] CO₂ stats  (4 × int16 LE, scale ×1)
 *           [26..29] Timestamp  (uint32 LE, ms)
 *           [30]    Reserved  = 0x00
 *
 * @param  temp_stats  Statistics for the temperature sensor.
 * @param  hum_stats   Statistics for the humidity sensor.
 * @param  co2_stats   Statistics for the CO₂ sensor.
 * @param  timestamp   Current system tick in milliseconds.
 */
void ble_adv_build_payload(const stats_result_t *temp_stats,
                           const stats_result_t *hum_stats,
                           const stats_result_t *co2_stats,
                           uint32_t              timestamp)
{
    uint8_t pos = 0;

    /* Clear the payload buffer before rebuilding. */
    memset(g_payload, 0, sizeof(g_payload));

    /* Byte 0: Magic header — identifies this packet as an EnvSense sensor report. */
    g_payload[pos++] = BLE_MAGIC_HEADER;      /* 0xBD */

    /* Byte 1: Payload version — allows future format changes. */
    g_payload[pos++] = BLE_PAYLOAD_VERSION;   /* 0x01 */

    /* Bytes 2–9: Temperature statistics (scale ×10 → 0.1 °C resolution). */
    pos = pack_stats(g_payload, pos, temp_stats, BLE_SCALE_TEMP);

    /* Bytes 10–17: Humidity statistics (scale ×10 → 0.1 % RH resolution). */
    pos = pack_stats(g_payload, pos, hum_stats, BLE_SCALE_HUMIDITY);

    /* Bytes 18–25: CO₂ statistics (scale ×1 → 1 ppm resolution). */
    pos = pack_stats(g_payload, pos, co2_stats, BLE_SCALE_CO2);

    /* Bytes 26–29: Timestamp in milliseconds (little-endian uint32). */
    pos = pack_uint32(g_payload, pos, timestamp);

    /* Byte 30: Reserved / padding byte — always 0x00. */
    g_payload[pos] = 0x00;

    platform_log("[BLE ] Payload built at T=%u ms. (pos after fill=%u)", (unsigned)timestamp, (unsigned)pos);
}

/* =========================================================================
 * ble_adv_send_report
 * ========================================================================= */

/**
 * @brief  Send (advertise) the previously built payload.
 *
 *         Calls platform_ble_update_payload() to hand the byte buffer to the
 *         BLE radio controller, then calls platform_ble_advertise() to trigger
 *         the advertisement event.
 *
 *         Also logs a human-readable summary of the payload for debugging.
 *         The hex dump shows the full 31 bytes of the packet, making it easy
 *         to verify the encoding without a BLE sniffer.
 */
void ble_adv_send_report(void)
{
    /* Push payload bytes to the BLE controller (or mock). */
    platform_ble_update_payload(g_payload, BLE_PAYLOAD_SIZE);

    /* Trigger the advertisement event. */
    platform_ble_advertise();

    /* Log full hex dump for verification/debugging. */
    platform_log("[BLE ] Full payload hex dump:");
    char hex_line[96];
    int  offset = 0;
    for (uint8_t i = 0; i < BLE_PAYLOAD_SIZE; i++) {
        offset += snprintf(hex_line + offset, sizeof(hex_line) - (size_t)offset,
                           "%02X ", g_payload[i]);
        if (((i + 1) % 8 == 0) || (i == BLE_PAYLOAD_SIZE - 1)) {
            platform_log("[BLE ]   %s", hex_line);
            offset = 0;
            hex_line[0] = '\0';
        }
    }

    /* Decode and log the human-readable statistics for quick verification.
     * Decode by reversing the scale factor: divide int16 by scale to get float. */
    int16_t t_min, t_max, t_med, t_std;
    int16_t h_min, h_max, h_med, h_std;
    int16_t c_min, c_max, c_med, c_std;

    /* Unpack temperature (bytes 2-9) */
    t_min = (int16_t)(g_payload[2]  | (g_payload[3]  << 8));
    t_max = (int16_t)(g_payload[4]  | (g_payload[5]  << 8));
    t_med = (int16_t)(g_payload[6]  | (g_payload[7]  << 8));
    t_std = (int16_t)(g_payload[8]  | (g_payload[9]  << 8));

    /* Unpack humidity (bytes 10-17) */
    h_min = (int16_t)(g_payload[10] | (g_payload[11] << 8));
    h_max = (int16_t)(g_payload[12] | (g_payload[13] << 8));
    h_med = (int16_t)(g_payload[14] | (g_payload[15] << 8));
    h_std = (int16_t)(g_payload[16] | (g_payload[17] << 8));

    /* Unpack CO₂ (bytes 18-25) */
    c_min = (int16_t)(g_payload[18] | (g_payload[19] << 8));
    c_max = (int16_t)(g_payload[20] | (g_payload[21] << 8));
    c_med = (int16_t)(g_payload[22] | (g_payload[23] << 8));
    c_std = (int16_t)(g_payload[24] | (g_payload[25] << 8));

    platform_log("[BLE ] Decoded stats:");
    platform_log("[BLE ]   Temp (°C)  min=%.1f max=%.1f median=%.1f std=%.1f",
                 t_min/10.0f, t_max/10.0f, t_med/10.0f, t_std/10.0f);
    platform_log("[BLE ]   Hum  (%%)  min=%.1f max=%.1f median=%.1f std=%.1f",
                 h_min/10.0f, h_max/10.0f, h_med/10.0f, h_std/10.0f);
    platform_log("[BLE ]   CO2  (ppm) min=%d   max=%d   median=%d   std=%d",
                 (int)c_min, (int)c_max, (int)c_med, (int)c_std);
}
