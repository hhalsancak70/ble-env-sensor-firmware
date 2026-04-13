/**
 * @file    stats.c
 * @brief   Statistical Analysis over Circular Buffer Data.
 *
 *          PURPOSE:
 *          Computes four statistics over all valid samples in a circular
 *          buffer: minimum, maximum, median, and population standard deviation.
 *
 *          These statistics are transmitted in the BLE advertisement packet
 *          every 30 seconds, giving the receiving host a compact representation
 *          of one full report window's worth of sensor behaviour.
 *
 *          DESIGN DECISIONS:
 *
 *          1. Non-destructive computation:
 *             The circular buffer is never modified.  All data is copied into
 *             a local stack array (BUFFER_SIZE = 30 floats = 120 bytes) before
 *             any sorting or transformation.  This is critical: modifying the
 *             buffer in-place would destroy the time-ordering required for the
 *             next sampling window.
 *
 *          2. Population standard deviation (σ, not s):
 *             We divide by N (not N-1) because the buffer contains the
 *             complete population for the reporting period — all 30 filtered
 *             readings from the last 30 seconds.  The sample-based correction
 *             (Bessel's correction, N-1) applies when estimating the variance
 *             of a larger population from a small random subset, which is not
 *             our case here.
 *
 *          3. Two-pass algorithm for standard deviation:
 *             Pass 1: compute mean.
 *             Pass 2: accumulate sum of squared deviations from the mean.
 *             This avoids catastrophic cancellation that can occur in the
 *             one-pass formula (Σx² - (Σx)²/N) when values are large and
 *             close together.
 *
 *          4. Empty buffer guard:
 *             If count == 0, all result fields are set to 0.0f and
 *             STATUS_ERROR is returned so the caller can skip the BLE
 *             transmission cycle.
 *
 *          FORMULA REFERENCE:
 *            mean    = (1/N) * Σ x_i
 *            std_dev = sqrt( (1/N) * Σ (x_i - mean)² )
 *            median  = sorted[N/2]                         when N is odd
 *            median  = (sorted[N/2 - 1] + sorted[N/2]) / 2 when N is even
 */

#include "stats.h"
#include <math.h>     /* sqrtf() */
#include <string.h>   /* memset  */

/* =========================================================================
 * Internal Helper: Insertion Sort (ascending, float array)
 * ========================================================================= */

/**
 * @brief  Sort a float array in ascending order (insertion sort).
 *
 *         Reused here from filter.c logic but kept local to this translation
 *         unit to avoid coupling modules through a shared internal symbol.
 *         For BUFFER_SIZE = 30, O(N²) is entirely acceptable (≤ 435 comparisons).
 */
static void sort_ascending(float *arr, uint8_t n)
{
    for (uint8_t i = 1; i < n; i++) {
        float key = arr[i];
        int8_t j  = (int8_t)i - 1;
        while (j >= 0 && arr[j] > key) {
            arr[j + 1] = arr[j];
            j--;
        }
        arr[j + 1] = key;
    }
}

/* =========================================================================
 * stats_calculate
 * ========================================================================= */

/**
 * @brief  Compute min, max, median, and std_dev over all buffer contents.
 *
 *         Step-by-step algorithm:
 *         ─────────────────────
 *         0. Guard: if count == 0 → zero out result, return STATUS_ERROR.
 *
 *         1. Copy all count valid samples from the circular buffer into a
 *            local float temp[] array using buffer_get().
 *
 *         2. First pass over temp[]:
 *              - Find min and max.
 *              - Accumulate sum for mean computation.
 *
 *         3. Compute mean = sum / count.
 *
 *         4. Sort temp[] in ascending order (insertion_sort).
 *            Median calculation:
 *              - Odd count : middle element → temp[count / 2]
 *              - Even count: average of the two middle elements
 *                             → (temp[count/2 - 1] + temp[count/2]) / 2.0f
 *            Using the average-of-two-middles formula is the standard
 *            statistical definition of the median and avoids the bias that
 *            arises from always picking the upper-middle element.
 *
 *         5. Second pass over temp[] (sorted, but that doesn't affect σ):
 *              - Accumulate sum of squared deviations: Σ(x_i - mean)².
 *
 *         6. std_dev = sqrt( sum_sq_dev / count ).
 *
 * @param  buf     Source circular buffer (read-only).
 * @param  result  Out-parameter: populated stats_result_t.
 * @return         STATUS_OK on success; STATUS_ERROR if buffer is empty.
 */
status_t stats_calculate(const circular_buffer_t *buf, stats_result_t *result)
{
    uint8_t count = buffer_count(buf);

    /* Guard: empty buffer — fill result with zeros and signal error. */
    if (count == 0) {
        result->min     = 0.0f;
        result->max     = 0.0f;
        result->median  = 0.0f;
        result->std_dev = 0.0f;
        return STATUS_ERROR;
    }

    /* Step 1: Copy all valid samples into a local temporary array.
     *
     * Stack cost: BUFFER_SIZE * sizeof(float) = 30 * 4 = 120 bytes.
     * This is acceptable for most embedded MCUs (typical stack ≥ 1 KB).
     * If stack is critically limited, a static local array could be used
     * (at the cost of re-entrancy, which is irrelevant on bare-metal). */
    float temp[BUFFER_SIZE];
    for (uint8_t i = 0; i < count; i++) {
        buffer_get(buf, i, &temp[i]);
    }

    /* Step 2: Single-pass scan for min, max, and sum. */
    float min_val = temp[0];
    float max_val = temp[0];
    float sum     = 0.0f;

    for (uint8_t i = 0; i < count; i++) {
        if (temp[i] < min_val) { min_val = temp[i]; }
        if (temp[i] > max_val) { max_val = temp[i]; }
        sum += temp[i];
    }

    /* Step 3: Compute arithmetic mean. */
    float mean = sum / (float)count;

    /* Step 4: Sort temp[] and extract the median.
     *
     * For an odd number of elements the median is the single middle element.
     * For an even number of elements the median is the arithmetic mean of the
     * two middle elements — this is the standard statistical definition and
     * avoids the half-index bias introduced by picking only the upper middle.
     *
     * Examples (sorted):
     *   count=5  → [10,20,30,40,50]  → median = 30          (index 2)
     *   count=4  → [10,20,30,40]     → median = (20+30)/2 = 25 (indices 1,2)
     *   count=30 → median = (temp[14] + temp[15]) / 2
     */
    sort_ascending(temp, count);

    float median;
    if (count % 2U == 1U) {
        /* Odd count: single middle element. */
        median = temp[count / 2U];
    } else {
        /* Even count: average of the two central elements. */
        median = (temp[(count / 2U) - 1U] + temp[count / 2U]) * 0.5f;
    }

    /* Step 5: Accumulate sum of squared deviations for std_dev.
     *
     * Note: temp[] is now sorted, but (x_i - mean)² is commutative in
     * ordering, so the sum is the same regardless of element order. */
    float sum_sq_dev = 0.0f;
    for (uint8_t i = 0; i < count; i++) {
        float deviation = temp[i] - mean;
        sum_sq_dev += deviation * deviation;
    }

    /* Step 6: Population standard deviation. */
    float std_dev = sqrtf(sum_sq_dev / (float)count);

    /* Populate the output structure. */
    result->min     = min_val;
    result->max     = max_val;
    result->median  = median;
    result->std_dev = std_dev;

    return STATUS_OK;
}
