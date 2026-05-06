/**
 * @file    main.c
 * @brief   Firmware Entry Point — EnvSense Environmental Sensing Device.
 *
 *          This file contains the sole entry point, main().
 *
 *          All initialisation and run-loop logic is encapsulated in app.c
 *          behind the app_init() / app_run() interface.  main() deliberately
 *          contains no firmware logic — it exists only to satisfy the C
 *          runtime entry point contract and to make the code structure
 *          immediately legible during an interview or code review.
 *
 *          On a real MCU (STM32, nRF52, etc.) main() is reached after the
 *          C runtime (startup_stm32xxx.s / gcc_startup_nrf52.s) has:
 *            1. Initialised the .data section (copied from Flash to RAM).
 *            2. Zeroed the .bss section.
 *            3. Called static constructors (C++ only).
 *          None of those steps are visible here — they happen in the start-up
 *          assembly file, not in C code.
 */

#include "app.h"

/**
 * @brief  Firmware entry point.
 *
 *         Calls app_init() to set up all subsystems, then hands control to
 *         app_run() which never returns.
 *
 *         The return type is int (required by the C standard) but the
 *         function never actually returns on the target hardware.
 */
int main(void)
{
    /* Initialise all firmware subsystems. */
    app_init();

    /* Enter the main run-loop (infinite — never returns). */
    app_run();

    /* Unreachable on embedded hardware.
     * Return 0 satisfies the ANSI C standard and avoids compiler warnings
     * in the host (PC) build. */
    return 0;
}
