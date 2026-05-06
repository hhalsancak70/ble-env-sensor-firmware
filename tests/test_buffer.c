/**
 * @file  test_buffer.c
 * @brief Unit tests for the circular buffer module (buffer.c / buffer.h).
 *
 *  Tests cover:
 *    - Correct state after buffer_init()
 *    - count growth up to BUFFER_SIZE and saturation thereafter
 *    - Logical ordering guarantee: get(0) = oldest, get(count-1) = newest
 *    - Overwrite-oldest policy when the buffer is full
 *    - Wrap-around correctness across two full fill cycles
 *    - Out-of-range and empty-buffer guards on buffer_get()
 *    - buffer_count() API consistency
 *    - Re-initialisation clears all state
 */

#include "test_framework.h"
#include "buffer.h"
#include "common.h"

/* -------------------------------------------------------------------------
 * Tests
 * ---------------------------------------------------------------------- */

TEST(test_buffer_init_zeroes_state)
{
    circular_buffer_t b;
    /* Write garbage first. */
    b.head  = 0xFF;
    b.count = 0xFF;
    for (uint8_t i = 0; i < BUFFER_SIZE; i++) b.data[i] = 1234.0f;

    buffer_init(&b);

    ASSERT_EQ(b.head,  0);
    ASSERT_EQ(b.count, 0);
    for (uint8_t i = 0; i < BUFFER_SIZE; i++) {
        ASSERT_FLOAT_NEAR(b.data[i], 0.0f, 0.0001f);
    }
}

TEST(test_buffer_push_increments_count)
{
    circular_buffer_t b;
    buffer_init(&b);

    for (uint8_t i = 1; i <= 5U; i++) {
        buffer_push(&b, (float)i);
        ASSERT_EQ(b.count, i);
    }
}

TEST(test_buffer_count_saturates_at_max)
{
    circular_buffer_t b;
    buffer_init(&b);

    /* Push exactly BUFFER_SIZE items — count should equal BUFFER_SIZE. */
    for (uint8_t i = 0; i < BUFFER_SIZE; i++) {
        buffer_push(&b, (float)i);
    }
    ASSERT_EQ(b.count, BUFFER_SIZE);

    /* Push 5 more — count must not exceed BUFFER_SIZE. */
    for (int i = 0; i < 5; i++) {
        buffer_push(&b, 0.0f);
        ASSERT_EQ(b.count, BUFFER_SIZE);
    }
}

TEST(test_buffer_get_returns_values_in_order)
{
    circular_buffer_t b;
    buffer_init(&b);

    /* Push [1.0, 2.0, 3.0] and verify logical order. */
    buffer_push(&b, 1.0f);
    buffer_push(&b, 2.0f);
    buffer_push(&b, 3.0f);

    float v;
    ASSERT_TRUE(buffer_get(&b, 0, &v)); ASSERT_FLOAT_NEAR(v, 1.0f, 0.0001f);
    ASSERT_TRUE(buffer_get(&b, 1, &v)); ASSERT_FLOAT_NEAR(v, 2.0f, 0.0001f);
    ASSERT_TRUE(buffer_get(&b, 2, &v)); ASSERT_FLOAT_NEAR(v, 3.0f, 0.0001f);
}

TEST(test_buffer_get_empty_returns_false)
{
    circular_buffer_t b;
    buffer_init(&b);

    float v = 0.0f;
    ASSERT_FALSE(buffer_get(&b, 0, &v));
    /* value must not be touched */
    ASSERT_FLOAT_NEAR(v, 0.0f, 0.0001f);
}

TEST(test_buffer_get_out_of_range_returns_false)
{
    circular_buffer_t b;
    buffer_init(&b);

    buffer_push(&b, 5.0f);
    buffer_push(&b, 6.0f);

    float v = 0.0f;
    /* count == 2, so index 2 is out of range */
    ASSERT_FALSE(buffer_get(&b, 2, &v));
}

TEST(test_buffer_overwrite_oldest_on_full)
{
    circular_buffer_t b;
    buffer_init(&b);

    /* Fill completely with values 1 … BUFFER_SIZE. */
    for (uint8_t i = 1; i <= BUFFER_SIZE; i++) {
        buffer_push(&b, (float)i);
    }

    /* Push one more value (BUFFER_SIZE+1) — must overwrite the oldest (1.0). */
    buffer_push(&b, (float)(BUFFER_SIZE + 1));

    float v;
    /* get(0) must now be 2.0 (second-oldest), not 1.0. */
    ASSERT_TRUE(buffer_get(&b, 0, &v));
    ASSERT_FLOAT_NEAR(v, 2.0f, 0.0001f);

    /* get(count-1) must be the value we just pushed. */
    ASSERT_TRUE(buffer_get(&b, b.count - 1, &v));
    ASSERT_FLOAT_NEAR(v, (float)(BUFFER_SIZE + 1), 0.0001f);
}

TEST(test_buffer_full_wrap_two_cycles)
{
    /* Push 2 × BUFFER_SIZE values.  After both cycles only the last
     * BUFFER_SIZE values (31 … 60 for BUFFER_SIZE=30) must be accessible
     * in order. */
    circular_buffer_t b;
    buffer_init(&b);

    int total = BUFFER_SIZE * 2;
    for (int i = 1; i <= total; i++) {
        buffer_push(&b, (float)i);
    }

    ASSERT_EQ(b.count, BUFFER_SIZE);

    float v;
    for (uint8_t i = 0; i < BUFFER_SIZE; i++) {
        ASSERT_TRUE(buffer_get(&b, i, &v));
        float expected = (float)(BUFFER_SIZE + 1U + i);
        ASSERT_FLOAT_NEAR(v, expected, 0.0001f);
    }
}

TEST(test_buffer_count_api_matches_internal)
{
    circular_buffer_t b;
    buffer_init(&b);

    for (int i = 0; i < 10; i++) {
        buffer_push(&b, (float)i);
        ASSERT_EQ(buffer_count(&b), b.count);
    }
}

TEST(test_buffer_reinit_clears_data)
{
    circular_buffer_t b;
    buffer_init(&b);

    /* Fill partially. */
    for (int i = 0; i < 5; i++) buffer_push(&b, 99.0f);

    /* Re-initialise — everything must reset. */
    buffer_init(&b);

    ASSERT_EQ(b.head,  0);
    ASSERT_EQ(b.count, 0);
    for (uint8_t i = 0; i < BUFFER_SIZE; i++) {
        ASSERT_FLOAT_NEAR(b.data[i], 0.0f, 0.0001f);
    }
    /* get on re-initialised buffer must return false. */
    float v;
    ASSERT_FALSE(buffer_get(&b, 0, &v));
}

/* -------------------------------------------------------------------------
 * Suite entry point — called from test_main.c
 * ---------------------------------------------------------------------- */
void suite_buffer(void)
{
    SUITE("Buffer  (buffer.c)");
    RUN(test_buffer_init_zeroes_state);
    RUN(test_buffer_push_increments_count);
    RUN(test_buffer_count_saturates_at_max);
    RUN(test_buffer_get_returns_values_in_order);
    RUN(test_buffer_get_empty_returns_false);
    RUN(test_buffer_get_out_of_range_returns_false);
    RUN(test_buffer_overwrite_oldest_on_full);
    RUN(test_buffer_full_wrap_two_cycles);
    RUN(test_buffer_count_api_matches_internal);
    RUN(test_buffer_reinit_clears_data);
}
