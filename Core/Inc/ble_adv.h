/**
 * @file    ble_adv.h
 * @brief   BLE Advertisement (Report) API for the EnvSense firmware.
 *
 *          Builds a compact binary payload encoding the statistics results
 *          for all three sensors, and requests the platform layer to update
 *          the BLE advertisement data and trigger an advertisement event.
 *
 *          Payload encoding philosophy:
 *          Raw IEEE-754 floats are 4 bytes each.  For a resource-constrained
 *          BLE advertisement packet (max 31 bytes usable in a standard ADV_IND
 *          PDU), transmitting 12 floats (3 sensors × 4 statistics) would
 *          consume 48 bytes — exceeding the limit.  Instead, each statistic is
 *          scaled into a signed 16-bit integer before packing, saving 50% of
 *          space while retaining adequate precision:
 *            - Temperature : ×10  → e.g. 23.4 °C  → 234
 *            - Humidity    : ×10  → e.g. 48.5 %   → 485
 *            - CO₂         : ×1   → e.g. 620 ppm  → 620  (integer already)
 *
 *          Payload layout (31 bytes total — matches max BLE ADV payload):
 *            [0]         Magic header byte  (0xBD — EnvSense signature)
 *            [1]         Payload version    (0x01)
 *            [2..9]      Temperature stats  (4 × int16_t: min, max, med, std)
 *            [10..17]    Humidity stats     (4 × int16_t)
 *            [18..25]    CO₂ stats          (4 × int16_t)
 *            [26..29]    Timestamp (ms/256 truncated to uint32_t, LSB first)
 *            [30]        Reserved (0x00)
 */

#ifndef BLE_ADV_H
#define BLE_ADV_H

#include <stdint.h>
#include "common.h"

/* =========================================================================
 * Payload Constants
 * ========================================================================= */

#define BLE_PAYLOAD_SIZE     31U   /**< Maximum ADV_IND usable payload bytes  */
#define BLE_MAGIC_HEADER     0xBDU /**< EnvSense firmware packet signature byte */
#define BLE_PAYLOAD_VERSION  0x01U /**< Payload structure version             */

/** Scale factors applied before float→int16 conversion. */
#define BLE_SCALE_TEMP       10    /**< Temperature ×10 (0.1 °C resolution)   */
#define BLE_SCALE_HUMIDITY   10    /**< Humidity    ×10 (0.1 % RH resolution) */
#define BLE_SCALE_CO2        1     /**< CO₂         ×1  (1 ppm resolution)    */

/* =========================================================================
 * API
 * ========================================================================= */

/**
 * @brief  Initialise the BLE advertisement module.
 *
 *         Clears the internal payload buffer and calls platform_ble_init().
 */
void ble_adv_init(void);

/**
 * @brief  Build the binary advertisement payload from statistics results.
 *
 *         Scales each float statistic to a signed 16-bit integer and packs
 *         all values into an internal byte array following the layout
 *         documented in the file header.
 *
 * @param  temp_stats  Statistics result for the temperature sensor.
 * @param  hum_stats   Statistics result for the humidity sensor.
 * @param  co2_stats   Statistics result for the CO₂ sensor.
 * @param  timestamp   Current system tick (ms) to embed in the packet.
 */
void ble_adv_build_payload(const stats_result_t *temp_stats,
                           const stats_result_t *hum_stats,
                           const stats_result_t *co2_stats,
                           uint32_t              timestamp);

/**
 * @brief  Send (advertise) the previously built payload.
 *
 *         Calls platform_ble_update_payload() to push the byte array to the
 *         BLE controller, then calls platform_ble_advertise() to trigger the
 *         advertisement event.  Also logs the payload contents for debugging.
 */
void ble_adv_send_report(void);

#endif /* BLE_ADV_H */
