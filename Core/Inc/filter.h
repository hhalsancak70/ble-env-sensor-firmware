/**
 * @file    filter.h
 * @brief   Moving-Median Filter API for the EnvSense firmware.
 *
 *          Declares the filter state structure and the two public functions:
 *            - filter_init()   — Reset filter state for a channel.
 *            - filter_update() — Push a new sample and get the filtered value.
 *
 *          Why a median filter?
 *          Environmental sensors occasionally produce transient spike readings
 *          (electrical noise on I2C lines, sensor warm-up artefacts, cosmic
 *          radiation on ADCs, etc.).  A median filter is optimal for
 *          suppressing these isolated outliers because it is a rank-order
 *          statistic: it is immune to a single extreme value within the window.
 *          A mean filter, by contrast, would shift the output toward the
 *          outlier.  For a window size of FILTER_WINDOW_SIZE = 5, up to
 *          floor(5/2) = 2 outliers per window can be suppressed with no
 *          effect on the output.
 */

#ifndef FILTER_H
#define FILTER_H

#include <stdint.h>
#include "common.h"

/* =========================================================================
 * Filter State Structure
 * ========================================================================= */

/**
 * @brief  State for a single moving-median filter channel.
 *
 *         Each sensor gets its own filter_state_t instance so that they are
 *         completely independent (no shared state, no race conditions).
 *
 * @field  window  Ring-buffer holding the FILTER_WINDOW_SIZE most recent raw
 *                 samples.
 * @field  head    Index of the oldest sample (next write position).
 * @field  count   Number of valid samples currently in the window (ramps up
 *                 from 0 to FILTER_WINDOW_SIZE at start-up).  This avoids
 *                 sorting garbage values during the first few ticks.
 */
typedef struct {
    float    window[FILTER_WINDOW_SIZE]; /**< Circular sample window         */
    uint8_t  head;                       /**< Next write index (oldest slot) */
    uint8_t  count;                      /**< Valid samples in window (0-N)  */
} filter_state_t;

/* =========================================================================
 * API
 * ========================================================================= */

/**
 * @brief  Initialise (or reset) a filter state structure.
 *
 *         Must be called once before the first filter_update().  Sets all
 *         window slots to 0, resets head and count to 0.
 *
 * @param  state  Pointer to the filter_state_t to initialise.
 */
void filter_init(filter_state_t *state);

/**
 * @brief  Push a new raw sample into the filter and return the median.
 *
 *         Steps performed internally:
 *           1. Overwrite the oldest slot in the ring-buffer with the new sample.
 *           2. Advance head pointer (mod FILTER_WINDOW_SIZE).
 *           3. Increment count until it saturates at FILTER_WINDOW_SIZE.
 *           4. Copy the valid portion of the window into a temporary array.
 *           5. Sort the temporary array (insertion sort — safe, no alloc).
 *           6. Return the middle element of the sorted temporary array.
 *
 * @param  state   Pointer to the channel's filter state.
 * @param  sample  New raw sensor reading.
 * @return         Median-filtered output value.
 */
float filter_update(filter_state_t *state, float sample);

#endif /* FILTER_H */
