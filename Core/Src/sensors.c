/**
 * @file    sensors.c
 * @brief   Sensor Read Layer — Mock + Real-Hardware Integration Points.
 *
 *          PURPOSE:
 *          Provides a hardware-agnostic interface to the three environmental
 *          sensors.  In the first (mock) version all readings are supplied by
 *          platform_mock_sensor_value().  When real hardware is connected, only
 *          the I2C read sections inside sensor_read() need to be replaced —
 *          the rest of the firmware remains unchanged.
 *
 *          SENSORS TARGETED (three distinct devices, unique I2C addresses):
 *          ──────────────────────────────────────────────────────────────────
 *           Channel     | Device | Manufacturer | 7-bit Addr | Parameter
 *           ────────────┼────────┼──────────────┼────────────┼─────────────────
 *           Temperature | TMP117 | Texas Instr. |    0x48    | Temp (°C)
 *           Humidity    | SHT31  | Sensirion    |    0x44    | RH (%)
 *           CO₂         | SCD41  | Sensirion    |    0x62    | CO₂ (ppm)
 *
 *          REAL HARDWARE I2C INTEGRATION PATTERN (per sensor):
 *            1. Write trigger/command byte(s) — I2C write transaction.
 *            2. Wait for conversion (sensor-specific — see datasheets).
 *            3. Read raw bytes — I2C read transaction.
 *            4. Apply datasheet formula to convert raw → physical float.
 *            5. Return the float value to the caller.
 */

#include "sensors.h"
#include "platform.h"

/* =========================================================================
 * sensors_init
 * ========================================================================= */

/**
 * @brief  Initialise all sensor hardware.
 *
 *         MOCK VERSION: logs simulated detection with correct device names
 *         and unique I2C addresses for each of the three sensor channels.
 *
 *         REAL HARDWARE — replace the log calls below with:
 *
 *           // 1. Initialise the I2C peripheral
 *           HAL_I2C_Init(&hi2c1);
 *
 *           // 2. TMP117 — reads are available immediately after power-on.
 *           //    Optionally verify by reading the Device ID register (0x0F):
 *           //    expected value = 0x0117.
 *           tmp117_verify_id(&hi2c1, SENSOR_TMP117_ADDR);
 *
 *           // 3. SHT31 — issue a soft reset, then wait 2 ms before first read.
 *           sht31_soft_reset(&hi2c1, SENSOR_SHT31_ADDR);
 *           HAL_Delay(2);
 *
 *           // 4. SCD41 — send "start periodic measurement" command (0x21B1),
 *           //    wait at least 5 000 ms, then poll data-ready before reading.
 *           scd41_start_periodic_measurement(&hi2c1, SENSOR_SCD41_ADDR);
 *           HAL_Delay(5000);
 */
void sensors_init(void)
{
    platform_log("[SENS] Initialising sensor layer...");

    /*
     * REAL HARDWARE: replace these log statements with the actual I2C
     * initialisation sequence described in the comment above.
     */

    /* Three distinct sensors, each with a unique I2C address. */
    platform_log("[SENS] [MOCK] Temperature sensor : TMP117  @ 0x%02X", SENSOR_TMP117_ADDR);
    platform_log("[SENS] [MOCK] Humidity sensor    : SHT31   @ 0x%02X", SENSOR_SHT31_ADDR);
    platform_log("[SENS] [MOCK] CO2 sensor         : SCD41   @ 0x%02X", SENSOR_SCD41_ADDR);
    platform_log("[SENS] Sensor layer ready. (3 devices, 3 unique addresses)");
}

/* =========================================================================
 * sensor_read
 * ========================================================================= */

/**
 * @brief  Read one sensor channel and return the physical value as a float.
 *
 *         MOCK VERSION:
 *         Delegates to platform_mock_sensor_value(), which returns a
 *         pseudo-random value in the sensor's realistic physical range.
 *
 *         REAL HARDWARE — replace the platform_mock_sensor_value() calls in
 *         each case arm with the appropriate I2C read sequence:
 *
 *         TMP117 (temperature):
 *           // Read 2-byte signed raw from register 0x00
 *           uint8_t buf[2];
 *           HAL_I2C_Mem_Read(&hi2c1, SENSOR_TMP117_ADDR<<1, 0x00, 1, buf, 2, 100);
 *           int16_t raw = (int16_t)((buf[0] << 8) | buf[1]);
 *           value = (float)raw * 0.0078125f;  // LSB = 7.8125 m°C
 *
 *         SHT31 (humidity):
 *           // Send single-shot measurement command: 0x2C, 0x06 (high repeatability)
 *           uint8_t cmd[2] = {0x2C, 0x06};
 *           HAL_I2C_Master_Transmit(&hi2c1, SENSOR_SHT31_ADDR<<1, cmd, 2, 100);
 *           HAL_Delay(15);  // max conversion time at high repeatability
 *           uint8_t data[6];
 *           HAL_I2C_Master_Receive(&hi2c1, SENSOR_SHT31_ADDR<<1, data, 6, 100);
 *           uint16_t raw_rh = ((uint16_t)data[3] << 8) | data[4];
 *           value = 100.0f * (float)raw_rh / 65535.0f;
 *
 *         SCD41 (CO₂):
 *           // Poll data-ready, then read measurement
 *           uint16_t ready = 0;
 *           scd41_get_data_ready_status(&hi2c1, &ready);
 *           if (ready & 0x07FF) {
 *               uint16_t co2_ppm;
 *               scd41_read_measurement(&hi2c1, &co2_ppm, NULL, NULL);
 *               value = (float)co2_ppm;
 *           }
 *
 * @param  sensor  Target sensor channel.
 * @return         Sensor reading as float in the sensor's physical unit.
 */
float sensor_read(sensor_t sensor)
{
    float value = 0.0f;

    switch (sensor)
    {
        case SENSOR_TEMPERATURE:
        {
            /*
             * REAL HARDWARE: TMP117 @ 0x48 — replace with HAL_I2C_Mem_Read()
             * sequence and the 0.0078125 f conversion formula shown above.
             */
            value = platform_mock_sensor_value(SENSOR_TEMPERATURE);
            break;
        }

        case SENSOR_HUMIDITY:
        {
            /*
             * REAL HARDWARE: SHT31 @ 0x44 — replace with single-shot command
             * sequence, 15 ms wait, and the 100/65535 conversion shown above.
             */
            value = platform_mock_sensor_value(SENSOR_HUMIDITY);
            break;
        }

        case SENSOR_CO2:
        {
            /*
             * REAL HARDWARE: SCD41 @ 0x62 — poll data-ready, then read
             * 16-bit CO₂ value from the periodic measurement output.
             */
            value = platform_mock_sensor_value(SENSOR_CO2);
            break;
        }

        default:
            platform_log("[SENS] ERROR: Unknown sensor id=%d", (int)sensor);
            value = 0.0f;
            break;
    }

    return value;
}
