/**
 * @file    buffer.c
 * @brief   Circular Buffer Implementation for per-sensor filtered sample storage.
 *
 *          PURPOSE:
 *          Maintains a fixed-size ring-buffer of float values for each sensor
 *          channel.  Once BUFFER_SIZE (30) entries are stored, new pushes
 *          silently overwrite the oldest entry, ensuring the buffer always
 *          contains the most recent 30 seconds of filtered data.
 *
 *          INDEXING MODEL:
 *          The buffer uses a "head points to next-write" convention:
 *            - head  : index of the slot that WILL be written by the next push.
 *            - count : number of valid entries (0 … BUFFER_SIZE).
 *
 *          After a push:
 *            head = (head + 1) % BUFFER_SIZE
 *
 *          The oldest valid entry is at physical index:
 *            oldest_phys = (head - count + BUFFER_SIZE) % BUFFER_SIZE
 *
 *          buffer_get(index=0) returns the oldest; buffer_get(index=count-1)
 *          returns the newest.  This logical ordering is what stats.c expects.
 *
 *          OVERFLOW POLICY: OVERWRITE OLDEST
 *          When count == BUFFER_SIZE, the buffer is full.  A new push still
 *          writes to head (the oldest slot, since it has been lapped) and
 *          advances head — count stays at BUFFER_SIZE.  This is the standard
 *          policy for real-time embedded systems: fresh data is more relevant
 *          than stale data.
 *
 *          MEMORY:
 *          All storage is allocated inside the struct (stack or static).
 *          No heap allocation is ever performed.
 */

#include "buffer.h"
#include <string.h>   /* memset */

/* =========================================================================
 * buffer_init
 * ========================================================================= */

/**
 * @brief  Initialise (or reset) a circular buffer.
 *
 *         Clears the data array to 0.0f, resets head and count to 0.
 */
void buffer_init(circular_buffer_t *buf)
{
    memset(buf->data, 0, sizeof(buf->data));
    buf->head  = 0;
    buf->count = 0;
}

/* =========================================================================
 * buffer_push
 * ========================================================================= */

/**
 * @brief  Push a new filtered sample into the circular buffer.
 *
 *         The new sample is always written to buf->data[buf->head].
 *         Then head is advanced modulo BUFFER_SIZE.
 *
 *         If the buffer is NOT yet full (count < BUFFER_SIZE):
 *           - count is incremented so that the new slot is now tracked.
 *
 *         If the buffer IS full (count == BUFFER_SIZE):
 *           - head is advanced (overwriting the oldest slot).
 *           - count stays at BUFFER_SIZE (it is already saturated).
 *           - The oldest entry is silently discarded.
 *
 * @param  buf     Target buffer.
 * @param  sample  Filtered value to store.
 */
void buffer_push(circular_buffer_t *buf, float sample)
{
    /* Write the new sample into the current head slot. */
    buf->data[buf->head] = sample;

    /* Advance head to the next slot (wrapping around). */
    buf->head = (uint8_t)((buf->head + 1U) % BUFFER_SIZE);

    /* Grow count until the buffer is full; after that keep it saturated. */
    if (buf->count < BUFFER_SIZE) {
        buf->count++;
    }
    /* When count == BUFFER_SIZE and head advances, the slot just written
     * becomes the newest, and the slot at the new head becomes the oldest.
     * No additional adjustment needed — the math in buffer_get handles it. */
}

/* =========================================================================
 * buffer_get
 * ========================================================================= */

/**
 * @brief  Retrieve sample at logical index (0 = oldest, count-1 = newest).
 *
 *         Mapping from logical index to physical array index:
 *
 *           physical = (head - count + index + BUFFER_SIZE) % BUFFER_SIZE
 *
 *         Explanation:
 *           (head - count) gives the physical index of the oldest entry.
 *           Adding index steps forward from there.
 *           Adding BUFFER_SIZE before the modulo ensures we never compute
 *           a negative value (C's '%' operator can return negative results
 *           for negative operands, which would be undefined on uint8_t).
 *
 * @param  buf    Source buffer (read-only).
 * @param  index  Logical index (0 … count-1).
 * @param  value  Out-parameter for the retrieved sample.
 * @return        true on success; false if index ≥ count.
 */
bool buffer_get(const circular_buffer_t *buf, uint8_t index, float *value)
{
    /* Guard: index must be within the valid range. */
    if (index >= buf->count) {
        return false;
    }

    /* Compute the physical array index.
     * We cast to uint16_t for intermediate arithmetic to avoid overflow when
     * (head - count + index) could temporarily be negative if uint8_t wraps. */
    uint16_t phys = ((uint16_t)buf->head
                     + (uint16_t)BUFFER_SIZE
                     - (uint16_t)buf->count
                     + (uint16_t)index)
                    % (uint16_t)BUFFER_SIZE;

    *value = buf->data[phys];
    return true;
}

/* =========================================================================
 * buffer_count
 * ========================================================================= */

/**
 * @brief  Return the number of valid samples currently in the buffer.
 *
 * @param  buf  Source buffer.
 * @return      Count of valid entries (0 … BUFFER_SIZE).
 */
uint8_t buffer_count(const circular_buffer_t *buf)
{
    return buf->count;
}
