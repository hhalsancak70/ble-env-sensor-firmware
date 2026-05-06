/**
 * @file  test_stats.c
 * @brief Unit tests for the statistics module (stats.c / stats.h).
 *
 *  Tests cover:
 *    - Empty buffer guard (STATUS_ERROR + zero output)
 *    - Single-element: min = max = median = value, std_dev = 0
 *    - Two-element even median: average of both
 *    - Known odd-count dataset with hand-calculated expected values
 *    - Known even-count dataset with hand-calculated expected values
 *    - All-same-value dataset: std_dev = 0
 *    - Negative values (e.g. sub-zero temperatures)
 *    - Non-destructive: calling twice yields identical results
 *    - Full buffer (30 elements) with an arithmetic sequence
 */

#include "test_framework.h"
#include "stats.h"
#include "buffer.h"
#include "common.h"
#include <math.h>

/* -------------------------------------------------------------------------
 * Helper: fill a buffer with an array of floats.
 * ---------------------------------------------------------------------- */
static void fill_buffer(circular_buffer_t *b, const float *vals, int n)
{
    buffer_init(b);
    for (int i = 0; i < n; i++) {
        buffer_push(b, vals[i]);
    }
}

/* -------------------------------------------------------------------------
 * Tests
 * ---------------------------------------------------------------------- */

TEST(test_stats_empty_buffer_returns_error)
{
    circular_buffer_t b;
    buffer_init(&b);

    stats_result_t r;
    status_t s = stats_calculate(&b, &r);

    ASSERT_EQ(s, STATUS_ERROR);
    ASSERT_FLOAT_NEAR(r.min,     0.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.max,     0.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.median,  0.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.std_dev, 0.0f, 0.0001f);
}

TEST(test_stats_single_element_min_max_median)
{
    float vals[] = { 42.0f };
    circular_buffer_t b;
    fill_buffer(&b, vals, 1);

    stats_result_t r;
    status_t s = stats_calculate(&b, &r);

    ASSERT_EQ(s, STATUS_OK);
    ASSERT_FLOAT_NEAR(r.min,    42.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.max,    42.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.median, 42.0f, 0.0001f);
}

TEST(test_stats_single_element_std_dev_zero)
{
    float vals[] = { 42.0f };
    circular_buffer_t b;
    fill_buffer(&b, vals, 1);

    stats_result_t r;
    stats_calculate(&b, &r);

    ASSERT_FLOAT_NEAR(r.std_dev, 0.0f, 0.0001f);
}

TEST(test_stats_two_elements_even_median)
{
    /* [10, 20] → even N=2, median = (10+20)/2 = 15. */
    float vals[] = { 10.0f, 20.0f };
    circular_buffer_t b;
    fill_buffer(&b, vals, 2);

    stats_result_t r;
    stats_calculate(&b, &r);

    ASSERT_FLOAT_NEAR(r.min,    10.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.max,    20.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.median, 15.0f, 0.001f);
}

TEST(test_stats_known_odd_dataset)
{
    /* [10, 20, 30, 40, 50]:
     *   min=10, max=50, median=30
     *   mean=30, deviations=[-20,-10,0,10,20]
     *   sum_sq=1000, std_dev=sqrt(1000/5)=sqrt(200)≈14.142 */
    float vals[] = { 10.0f, 20.0f, 30.0f, 40.0f, 50.0f };
    circular_buffer_t b;
    fill_buffer(&b, vals, 5);

    stats_result_t r;
    status_t s = stats_calculate(&b, &r);

    ASSERT_EQ(s, STATUS_OK);
    ASSERT_FLOAT_NEAR(r.min,     10.0f,  0.001f);
    ASSERT_FLOAT_NEAR(r.max,     50.0f,  0.001f);
    ASSERT_FLOAT_NEAR(r.median,  30.0f,  0.001f);
    ASSERT_FLOAT_NEAR(r.std_dev, 14.142f, 0.01f);
}

TEST(test_stats_known_even_dataset)
{
    /* [10, 20, 30, 40]:
     *   min=10, max=40, median=(20+30)/2=25
     *   mean=25, deviations=[-15,-5,5,15]
     *   sum_sq=500, std_dev=sqrt(500/4)=sqrt(125)≈11.180 */
    float vals[] = { 10.0f, 20.0f, 30.0f, 40.0f };
    circular_buffer_t b;
    fill_buffer(&b, vals, 4);

    stats_result_t r;
    stats_calculate(&b, &r);

    ASSERT_FLOAT_NEAR(r.min,     10.0f,  0.001f);
    ASSERT_FLOAT_NEAR(r.max,     40.0f,  0.001f);
    ASSERT_FLOAT_NEAR(r.median,  25.0f,  0.001f);
    ASSERT_FLOAT_NEAR(r.std_dev, 11.180f, 0.01f);
}

TEST(test_stats_all_same_std_dev_zero)
{
    circular_buffer_t b;
    buffer_init(&b);
    for (int i = 0; i < 10; i++) buffer_push(&b, 5.0f);

    stats_result_t r;
    stats_calculate(&b, &r);

    ASSERT_FLOAT_NEAR(r.min,     5.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.max,     5.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.median,  5.0f, 0.0001f);
    ASSERT_FLOAT_NEAR(r.std_dev, 0.0f, 0.0001f);
}

TEST(test_stats_negative_values)
{
    /* [-10, -5, 0, 5, 10]:
     *   min=-10, max=10, median=0
     *   mean=0, sum_sq=250, std_dev=sqrt(250/5)=sqrt(50)≈7.071 */
    float vals[] = { -10.0f, -5.0f, 0.0f, 5.0f, 10.0f };
    circular_buffer_t b;
    fill_buffer(&b, vals, 5);

    stats_result_t r;
    status_t s = stats_calculate(&b, &r);

    ASSERT_EQ(s, STATUS_OK);
    ASSERT_FLOAT_NEAR(r.min,     -10.0f, 0.001f);
    ASSERT_FLOAT_NEAR(r.max,      10.0f, 0.001f);
    ASSERT_FLOAT_NEAR(r.median,    0.0f, 0.001f);
    ASSERT_FLOAT_NEAR(r.std_dev,  7.071f, 0.01f);
}

TEST(test_stats_does_not_modify_buffer)
{
    float vals[] = { 10.0f, 20.0f, 30.0f, 40.0f, 50.0f };
    circular_buffer_t b;
    fill_buffer(&b, vals, 5);

    stats_result_t r1, r2;
    stats_calculate(&b, &r1);
    stats_calculate(&b, &r2);

    ASSERT_FLOAT_NEAR(r1.min,     r2.min,     0.0001f);
    ASSERT_FLOAT_NEAR(r1.max,     r2.max,     0.0001f);
    ASSERT_FLOAT_NEAR(r1.median,  r2.median,  0.0001f);
    ASSERT_FLOAT_NEAR(r1.std_dev, r2.std_dev, 0.0001f);
    ASSERT_EQ(buffer_count(&b), 5);
}

TEST(test_stats_full_buffer_arithmetic_sequence)
{
    /* Push 1.0 … 30.0  (BUFFER_SIZE = 30, even N).
     *   min=1, max=30
     *   median = (temp[14]+temp[15])/2 = (15+16)/2 = 15.5
     *   mean = 15.5
     *   variance = E[X²] - mean²
     *            = (30*31*61/6)/30 - 15.5²
     *            = 1891/6 - 240.25 ≈ 74.917
     *   std_dev ≈ 8.655 */
    circular_buffer_t b;
    buffer_init(&b);
    for (uint8_t i = 1; i <= BUFFER_SIZE; i++) buffer_push(&b, (float)i);

    stats_result_t r;
    status_t s = stats_calculate(&b, &r);

    ASSERT_EQ(s, STATUS_OK);
    ASSERT_FLOAT_NEAR(r.min,     1.0f,  0.001f);
    ASSERT_FLOAT_NEAR(r.max,    30.0f,  0.001f);
    ASSERT_FLOAT_NEAR(r.median, 15.5f,  0.001f);
    ASSERT_FLOAT_NEAR(r.std_dev, 8.655f, 0.01f);
}

/* -------------------------------------------------------------------------
 * Suite entry point — called from test_main.c
 * ---------------------------------------------------------------------- */
void suite_stats(void)
{
    SUITE("Stats   (stats.c)");
    RUN(test_stats_empty_buffer_returns_error);
    RUN(test_stats_single_element_min_max_median);
    RUN(test_stats_single_element_std_dev_zero);
    RUN(test_stats_two_elements_even_median);
    RUN(test_stats_known_odd_dataset);
    RUN(test_stats_known_even_dataset);
    RUN(test_stats_all_same_std_dev_zero);
    RUN(test_stats_negative_values);
    RUN(test_stats_does_not_modify_buffer);
    RUN(test_stats_full_buffer_arithmetic_sequence);
}
