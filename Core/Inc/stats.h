/**
 * @file    stats.h
 * @brief   Statistics Calculation API for the EnvSense firmware.
 *
 *          Computes min, max, median, and population standard deviation over
 *          the contents of one sensor's circular buffer.
 *
 *          Design decisions:
 *          - The original buffer is never modified; results are computed on a
 *            local stack copy.  This is essential: if stats worked in-place it
 *            would destroy sorting order and break subsequent operations.
 *          - Population standard deviation is used (dividing by N, not N-1)
 *            because the buffer contains the entire population of interest
 *            (last 30 seconds of filtered readings), not a sample drawn from
 *            a larger unknown population.
 *          - The empty-buffer case is handled gracefully: all result fields
 *            are set to 0.0f and STATUS_ERROR is returned so the caller can
 *            skip the BLE report cycle if needed.
 */

#ifndef STATS_H
#define STATS_H

#include "common.h"
#include "buffer.h"

/* =========================================================================
 * API
 * ========================================================================= */

/**
 * @brief  Calculate statistics over all valid samples in a circular buffer.
 *
 *         Algorithm summary:
 *           1. Copy all valid samples to a temporary stack array.
 *           2. Perform a single-pass scan for min, max, and sum (for mean).
 *           3. Sort the temporary array (insertion sort) to find the median.
 *           4. Compute population standard deviation via a second pass.
 *
 * @param  buf     Pointer to the source circular buffer (read-only).
 * @param  result  Out-parameter: populated with min, max, median, std_dev.
 * @return         STATUS_OK on success; STATUS_ERROR if the buffer is empty.
 */
status_t stats_calculate(const circular_buffer_t *buf, stats_result_t *result);

#endif /* STATS_H */
