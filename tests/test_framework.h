/**
 * @file  test_framework.h
 * @brief Minimal unit-test macros for the EnvSense firmware test suite.
 *
 *        g_pass / g_fail are defined once in test_main.c and shared across
 *        all translation units via the extern declarations below.
 */

#pragma once
#include <stdio.h>
#include <math.h>

/* Global counters — defined in test_main.c */
extern int g_pass;
extern int g_fail;

/* -------------------------------------------------------------------------
 * Assertion macros
 * ---------------------------------------------------------------------- */

#define ASSERT_TRUE(expr) do { \
    if (expr) { g_pass++; } \
    else { g_fail++; \
           printf("    FAIL  %s:%d — (%s) is false\n", __FILE__, __LINE__, #expr); } \
} while (0)

#define ASSERT_FALSE(expr)              ASSERT_TRUE(!(expr))
#define ASSERT_EQ(a, b)                 ASSERT_TRUE((a) == (b))
#define ASSERT_NE(a, b)                 ASSERT_TRUE((a) != (b))
#define ASSERT_FLOAT_NEAR(a, b, eps)    ASSERT_TRUE(fabsf((float)(a) - (float)(b)) <= (float)(eps))

/* -------------------------------------------------------------------------
 * Test runner helpers
 * ---------------------------------------------------------------------- */

/** Declare a test function. */
#define TEST(name) static void name(void)

/** Run a single test and print its result on one line. */
#define RUN(name) do { \
    int _before = g_fail; \
    printf("  %-58s", #name); \
    fflush(stdout); \
    name(); \
    printf("%s\n", (g_fail == _before) ? "OK" : "FAILED"); \
} while (0)

/** Print a section banner. */
#define SUITE(title) printf("\n[%s]\n", (title))
