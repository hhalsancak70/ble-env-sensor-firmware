/**
 * @file  test_main.c
 * @brief Test runner for the EnvSense firmware unit-test suite.
 *
 *        Defines the global pass/fail counters, runs each module's test
 *        suite in order, and exits with 0 (all pass) or 1 (any failure).
 */

#include "test_framework.h"
#include <stdio.h>

/* Global counters shared by all test translation units. */
int g_pass = 0;
int g_fail = 0;

/* Suite entry points declared in each test_*.c file. */
void suite_filter(void);
void suite_buffer(void);
void suite_stats(void);
void suite_ble_adv(void);

int main(void)
{
    printf("========================================\n");
    printf("  EnvSense Firmware — Unit Test Suite  \n");
    printf("========================================\n");

    suite_filter();
    suite_buffer();
    suite_stats();
    suite_ble_adv();

    int total = g_pass + g_fail;
    printf("\n========================================\n");
    if (g_fail == 0) {
        printf("  RESULT: ALL %d TESTS PASSED\n", total);
    } else {
        printf("  RESULT: %d/%d PASSED  —  %d FAILED\n",
               g_pass, total, g_fail);
    }
    printf("========================================\n");

    return (g_fail > 0) ? 1 : 0;
}
