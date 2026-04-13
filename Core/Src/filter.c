/**
 * @file    filter.c
 * @brief   Moving-Median Filter Implementation.
 *
 *          PURPOSE:
 *          Implements a sliding-window median filter for each sensor channel.
 *          The window is maintained as a circular ring-buffer of size
 *          FILTER_WINDOW_SIZE (5).  On each call to filter_update():
 *            1. The new sample overwrites the oldest slot in the ring-buffer.
 *            2. All valid samples are copied to a temporary stack array.
 *            3. The temporary array is sorted (insertion sort).
 *            4. The middle element is returned as the filtered output.
 *
 *          WHY MEDIAN FILTER?
 *          Environmental sensors occasionally emit transient spike readings
 *          caused by I2C line noise, sensor warm-up artefacts, or electrical
 *          interference.  A running mean would shift the output toward the
 *          spike.  A median filter is immune to up to floor(N/2) = 2 outliers
 *          within a window of N=5 — the spike simply does not reach the
 *          middle rank.  This makes it the best general-purpose pre-filter for
 *          environmental sensing pipelines.
 *
 *          WHY INSERTION SORT?
 *          The window size is fixed at 5 elements.  For N≤10, insertion sort
 *          has lower constant overhead than quicksort (no recursion, no pivot
 *          selection, no stack frames).  It is also stable and in-place, which
 *          is important for deterministic embedded execution.  O(N²) is fine
 *          here because N is a small constant.
 *
 *          WHY A TEMP COPY FOR SORTING?
 *          The ring-buffer stores samples in arrival order.  If we sorted the
 *          ring-buffer directly, we would lose the time-ordering information
 *          needed for correct overwrite behaviour in subsequent calls.  The
 *          temporary copy is a 5-element array on the stack — zero heap usage.
 */

#include "filter.h"
#include <string.h>   /* memcpy */

/* =========================================================================
 * Internal Helper: Insertion Sort (ascending, float array)
 * ========================================================================= */

/**
 * @brief  Sort an array of floats in ascending order using insertion sort.
 *
 *         Works in-place on the provided array of 'n' elements.
 *         This is a helper used only internally by filter_update().
 *
 * @param  arr  Array of floats to sort.
 * @param  n    Number of elements.
 */
static void insertion_sort(float *arr, uint8_t n)
{
    for (uint8_t i = 1; i < n; i++)
    {
        float key = arr[i];          /* Element to be positioned */
        int8_t j  = (int8_t)i - 1;

        /* Shift elements that are greater than 'key' one position to the right. */
        while (j >= 0 && arr[j] > key)
        {
            arr[j + 1] = arr[j];
            j--;
        }
        arr[j + 1] = key;            /* Insert key at the correct position */
    }
}

/* =========================================================================
 * filter_init
 * ========================================================================= */

/**
 * @brief  Initialise (or reset) a filter state structure.
 *
 *         Zeroes all window slots and resets head and count to 0.
 *         Must be called once per channel before the first filter_update().
 */
void filter_init(filter_state_t *state)
{
    memset(state->window, 0, sizeof(state->window));
    state->head  = 0;
    state->count = 0;
}

/* =========================================================================
 * filter_update
 * ========================================================================= */

/**
 * @brief  Push a new raw sample and return the median-filtered output.
 *
 *         Step-by-step:
 *         ─────────────
 *         1. Write the new sample into state->window[state->head], which is
 *            the oldest slot (or the next empty slot during warm-up).
 *
 *         2. Advance head: head = (head + 1) % FILTER_WINDOW_SIZE.
 *            This makes it point to the NEXT oldest slot — the slot that
 *            will be overwritten on the following call.
 *
 *         3. Increment count, saturating at FILTER_WINDOW_SIZE.  During the
 *            first N calls (warm-up), count < FILTER_WINDOW_SIZE, so we only
 *            sort the valid portion of the window instead of sorting garbage.
 *
 *         4. Copy count elements from the ring-buffer into a local temp[] array.
 *            Because the ring-buffer is circular and may wrap around, we use
 *            index arithmetic to copy in arrival order (though for sorting the
 *            order doesn't matter — any permutation is fine).
 *
 *         5. Sort temp[0..count-1] with insertion_sort().
 *
 *         6. Return temp[count/2] — the middle element of the sorted window.
 *            For count=1: returns the only element.
 *            For count=5: returns temp[2] — true median.
 *
 * @param  state   Per-channel filter state.
 * @param  sample  New raw sensor reading.
 * @return         Median-filtered value.
 */
float filter_update(filter_state_t *state, float sample)
{
    /* Step 1: Overwrite oldest slot with the new sample. */
    state->window[state->head] = sample;

    /* Step 2: Advance head pointer, wrapping around. */
    state->head = (uint8_t)((state->head + 1U) % FILTER_WINDOW_SIZE);

    /* Step 3: Increment count, clamped at FILTER_WINDOW_SIZE. */
    if (state->count < FILTER_WINDOW_SIZE) {
        state->count++;
    }

    /* Step 4: Copy valid window elements into a temporary stack array.
     *
     * The data in state->window is stored in ring-buffer order.  For the
     * purpose of finding the median the order of elements in temp[] does not
     * matter — we just need all count valid values present for sorting.
     *
     * The oldest valid element lives at:
     *   start_idx = (head - count + FILTER_WINDOW_SIZE) % FILTER_WINDOW_SIZE
     * We copy count elements starting from start_idx, wrapping as needed.
     */
    float temp[FILTER_WINDOW_SIZE];
    uint8_t start_idx = (uint8_t)((state->head + FILTER_WINDOW_SIZE - state->count) % FILTER_WINDOW_SIZE);

    for (uint8_t i = 0; i < state->count; i++) {
        uint8_t src_idx = (uint8_t)((start_idx + i) % FILTER_WINDOW_SIZE);
        temp[i] = state->window[src_idx];
    }

    /* Step 5: Sort the temporary array in ascending order. */
    insertion_sort(temp, state->count);

    /* Step 6: Return the median (middle element of the sorted array). */
    return temp[state->count / 2U];
}
