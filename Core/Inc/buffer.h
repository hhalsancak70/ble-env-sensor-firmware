/**
 * @file    buffer.h
 * @brief   Circular Buffer API for per-sensor filtered sample storage.
 *
 *          Each sensor channel owns one circular_buffer_t instance.
 *          The buffer holds the last BUFFER_SIZE (30) median-filtered samples,
 *          which corresponds to exactly one BLE report window at 1 Hz.
 *
 *          Overflow policy:
 *          When a new sample arrives and the buffer is already full, the oldest
 *          sample is silently overwritten.  This "overwrite-oldest" policy is
 *          standard for real-time embedded systems where stale data is less
 *          useful than fresh data, and dynamic memory allocation is avoided.
 *
 *          Storage:
 *          All storage is statically allocated inside circular_buffer_t.
 *          No dynamic memory is used — a hard requirement for safety-critical
 *          and resource-constrained embedded firmware.
 */

#ifndef BUFFER_H
#define BUFFER_H

#include <stdint.h>
#include <stdbool.h>
#include "common.h"

/* =========================================================================
 * Circular Buffer State Structure
 * ========================================================================= */

/**
 * @brief  State and storage for one sensor's circular buffer.
 *
 * @field  data   Static array holding up to BUFFER_SIZE float samples.
 * @field  head   Index where the NEXT write will go (always points to the
 *                slot that will be overwritten by the next push).
 * @field  count  Number of valid samples currently stored (0 … BUFFER_SIZE).
 *                Once count reaches BUFFER_SIZE the buffer is full and
 *                subsequent pushes overwrite the oldest entry.
 */
typedef struct {
    float    data[BUFFER_SIZE]; /**< Sample storage array (static)          */
    uint8_t  head;              /**< Next-write index (mod BUFFER_SIZE)     */
    uint8_t  count;             /**< Filled slots (saturates at BUFFER_SIZE)*/
} circular_buffer_t;

/* =========================================================================
 * API
 * ========================================================================= */

/**
 * @brief  Initialise (reset) a circular buffer.
 *
 *         Clears the data array, sets head = 0, count = 0.  Must be called
 *         before the first buffer_push().
 *
 * @param  buf  Pointer to the buffer to initialise.
 */
void buffer_init(circular_buffer_t *buf);

/**
 * @brief  Push a new sample into the buffer.
 *
 *         If the buffer is not yet full (count < BUFFER_SIZE), the sample is
 *         stored and count is incremented.  If the buffer is full, the sample
 *         overwrites the slot at head (i.e., the oldest entry), which then
 *         becomes the newest.  head is advanced modulo BUFFER_SIZE after
 *         each write.
 *
 * @param  buf     Pointer to the target buffer.
 * @param  sample  Filtered float value to store.
 */
void buffer_push(circular_buffer_t *buf, float sample);

/**
 * @brief  Retrieve sample at logical index i (0 = oldest, count-1 = newest).
 *
 *         The physical index in the data array is computed as:
 *           physical = (head - count + i + BUFFER_SIZE) % BUFFER_SIZE
 *         This mapping abstracts the ring topology from callers.
 *
 * @param  buf    Pointer to the buffer.
 * @param  index  Logical index (0 … count-1).
 * @param  value  Out-parameter: the sample value at the given logical index.
 * @return        true on success, false if index is out of range.
 */
bool buffer_get(const circular_buffer_t *buf, uint8_t index, float *value);

/**
 * @brief  Return the number of valid samples currently in the buffer.
 *
 * @param  buf  Pointer to the buffer.
 * @return      Number of valid samples (0 … BUFFER_SIZE).
 */
uint8_t buffer_count(const circular_buffer_t *buf);

#endif /* BUFFER_H */
