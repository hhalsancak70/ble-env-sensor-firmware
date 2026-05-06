/**
 * @file  test_filter.c
 * @brief Unit tests for the moving-median filter module (filter.c / filter.h).
 *
 *  Tests cover:
 *    - Correct state after filter_init()
 *    - Warm-up phase behaviour (count < FILTER_WINDOW_SIZE)
 *    - Spike suppression — the primary purpose of the filter
 *    - Circular-window rotation after more than FILTER_WINDOW_SIZE pushes
 *    - Independence of multiple filter channels
 */

#include "test_framework.h"
#include "filter.h"
#include "common.h"

/* -------------------------------------------------------------------------
 * Helper: push N identical values and return the last filtered result.
 * ---------------------------------------------------------------------- */
static float push_n(filter_state_t *f, float value, int n)
{
    float result = 0.0f;
    for (int i = 0; i < n; i++) {
        result = filter_update(f, value);
    }
    return result;
}

/* -------------------------------------------------------------------------
 * Tests
 * ---------------------------------------------------------------------- */

TEST(test_filter_init_zeroes_state)
{
    filter_state_t f;
    /* Write garbage so we can be sure memset ran. */
    f.head  = 0xFF;
    f.count = 0xFF;
    for (uint8_t i = 0; i < FILTER_WINDOW_SIZE; i++) f.window[i] = 9.9f;

    filter_init(&f);

    ASSERT_EQ(f.head,  0);
    ASSERT_EQ(f.count, 0);
    for (uint8_t i = 0; i < FILTER_WINDOW_SIZE; i++) {
        ASSERT_FLOAT_NEAR(f.window[i], 0.0f, 0.0001f);
    }
}

TEST(test_filter_single_sample_returns_itself)
{
    filter_state_t f;
    filter_init(&f);

    float out = filter_update(&f, 42.5f);
    ASSERT_FLOAT_NEAR(out, 42.5f, 0.0001f);
    ASSERT_EQ(f.count, 1);
}

TEST(test_filter_warmup_count_increments)
{
    filter_state_t f;
    filter_init(&f);

    for (uint8_t i = 1; i <= FILTER_WINDOW_SIZE; i++) {
        filter_update(&f, (float)i * 10.0f);
        uint8_t expected = (i < FILTER_WINDOW_SIZE) ? i : FILTER_WINDOW_SIZE;
        ASSERT_EQ(f.count, expected);
    }
    /* One more push must not increase count beyond the window size. */
    filter_update(&f, 999.0f);
    ASSERT_EQ(f.count, FILTER_WINDOW_SIZE);
}

TEST(test_filter_warmup_three_samples_median)
{
    /* Push [10, 30, 20]:  sorted → [10, 20, 30], count=3, median = temp[1] = 20. */
    filter_state_t f;
    filter_init(&f);

    filter_update(&f, 10.0f);
    filter_update(&f, 30.0f);
    float out = filter_update(&f, 20.0f);

    ASSERT_FLOAT_NEAR(out, 20.0f, 0.0001f);
}

TEST(test_filter_spike_at_center_suppressed)
{
    /* Push [25, 25, 100, 25, 25].
     * After 5 samples window = {25,25,100,25,25}.
     * Sorted: [25,25,25,25,100]. Median = temp[2] = 25. */
    filter_state_t f;
    filter_init(&f);

    filter_update(&f, 25.0f);
    filter_update(&f, 25.0f);
    filter_update(&f, 100.0f);  /* spike */
    filter_update(&f, 25.0f);
    float out = filter_update(&f, 25.0f);

    ASSERT_FLOAT_NEAR(out, 25.0f, 0.0001f);
}

TEST(test_filter_spike_at_start_suppressed)
{
    /* Push [100, 25, 25, 25, 25].
     * After 5 samples window = {25,25,25,25,100} (head wraps, 100 is oldest).
     * Sorted: [25,25,25,25,100]. Median = 25. */
    filter_state_t f;
    filter_init(&f);

    filter_update(&f, 100.0f);  /* spike */
    filter_update(&f, 25.0f);
    filter_update(&f, 25.0f);
    filter_update(&f, 25.0f);
    float out = filter_update(&f, 25.0f);

    ASSERT_FLOAT_NEAR(out, 25.0f, 0.0001f);
}

TEST(test_filter_spike_evicted_after_window)
{
    /* Fill window with [25,25,25,25,25], then confirm no spike remains. */
    filter_state_t f;
    filter_init(&f);

    /* Establish baseline. */
    push_n(&f, 25.0f, FILTER_WINDOW_SIZE);

    /* Inject spike — still inside the window. */
    filter_update(&f, 100.0f);

    /* Push 4 more normal values so the spike is fully evicted. */
    float out = 0.0f;
    for (uint8_t i = 0; i < FILTER_WINDOW_SIZE - 1U; i++) {
        out = filter_update(&f, 25.0f);
    }

    /* Window is now all 25s again — median must be 25. */
    ASSERT_FLOAT_NEAR(out, 25.0f, 0.0001f);
}

TEST(test_filter_all_same_returns_value)
{
    filter_state_t f;
    filter_init(&f);

    float out = push_n(&f, 7.0f, FILTER_WINDOW_SIZE * 3);

    ASSERT_FLOAT_NEAR(out, 7.0f, 0.0001f);
}

TEST(test_filter_independent_channels)
{
    /* Two filter instances must not share any state. */
    filter_state_t fa, fb;
    filter_init(&fa);
    filter_init(&fb);

    /* Saturate both windows with different values. */
    push_n(&fa, 10.0f, FILTER_WINDOW_SIZE);
    push_n(&fb, 90.0f, FILTER_WINDOW_SIZE);

    /* Inject a spike only into fa — fb must be unaffected. */
    filter_update(&fa, 999.0f);
    float out_b = filter_update(&fb, 90.0f);

    ASSERT_FLOAT_NEAR(out_b, 90.0f, 0.0001f);

    /* And fa's median should still suppress the single spike. */
    float out_a = filter_update(&fa, 10.0f);
    ASSERT_FLOAT_NEAR(out_a, 10.0f, 0.0001f);
}

/* -------------------------------------------------------------------------
 * Suite entry point — called from test_main.c
 * ---------------------------------------------------------------------- */
void suite_filter(void)
{
    SUITE("Filter  (filter.c)");
    RUN(test_filter_init_zeroes_state);
    RUN(test_filter_single_sample_returns_itself);
    RUN(test_filter_warmup_count_increments);
    RUN(test_filter_warmup_three_samples_median);
    RUN(test_filter_spike_at_center_suppressed);
    RUN(test_filter_spike_at_start_suppressed);
    RUN(test_filter_spike_evicted_after_window);
    RUN(test_filter_all_same_returns_value);
    RUN(test_filter_independent_channels);
}
