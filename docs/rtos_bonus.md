# Borda Firmware — RTOS Extension (Bonus Section)
## Producer-Consumer Design with FreeRTOS

---

## Overview

The non-RTOS version runs all logic in a single bare-metal loop.  This section
designs an RTOS extension using **FreeRTOS** that separates concerns into two
tasks with a shared queue:

- **Producer Task** — reads sensors at 1 Hz and pushes filtered samples to a queue
- **Consumer Task** — drains the queue, stores to buffers, computes stats, and sends BLE packets every 30 s

---

## 1. Producer Task Design

```c
/**
 * @brief Producer task: samples all sensors at SAMPLE_PERIOD_MS (1 Hz).
 *
 * Runs at a higher priority than the Consumer so that sampling is never
 * delayed by BLE work. Posts one sensor_sample_t message per sensor per tick.
 */

typedef struct {
    sensor_t  sensor;       /* Which sensor this reading is for  */
    float     filtered;     /* Median-filtered value             */
    uint32_t  timestamp_ms; /* Tick when the sample was taken    */
} sensor_sample_t;

/* FreeRTOS queue handle — shared between producer and consumer. */
static QueueHandle_t g_sample_queue;

void task_producer(void *pvParameters)
{
    (void)pvParameters;

    TickType_t last_wake_time = xTaskGetTickCount();

    for (;;)
    {
        /* Block until exactly SAMPLE_PERIOD_MS has elapsed since last wake.
         * vTaskDelayUntil() compensates for execution time, preventing drift. */
        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(SAMPLE_PERIOD_MS));

        uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);

        for (uint8_t s = 0; s < NUM_SENSORS; s++)
        {
            /* Read raw value and apply median filter (filters are producer-local
             * — no mutex needed since only this task touches them). */
            float raw      = sensor_read((sensor_t)s);
            float filtered = filter_update(&g_filters[s], raw);

            /* Build the sample message. */
            sensor_sample_t msg = {
                .sensor       = (sensor_t)s,
                .filtered     = filtered,
                .timestamp_ms = now
            };

            /* Post to queue without blocking (0 wait).
             * If the queue is full, the sample is DROPPED and backpressure
             * is logged — we prefer fresh data over blocking the producer. */
            if (xQueueSend(g_sample_queue, &msg, 0) != pdTRUE)
            {
                platform_log("[PROD] WARNING: Queue full — sample DROPPED for sensor %d", s);
                /* In a safety application: increment a dropped_sample_counter
                 * and assert/alert if the rate exceeds a threshold. */
            }
        }
    }
}
```

**Priority:** `PRODUCER_TASK_PRIORITY = tskIDLE_PRIORITY + 2`  
The producer must run at higher priority than the consumer so that sensor
sampling is never blocked by BLE payload construction.

---

## 2. Consumer Task Design

```c
/**
 * @brief Consumer task: drains the sample queue, fills circular buffers,
 *        and sends a BLE report every BLE_REPORT_PERIOD_MS.
 *
 * Runs at a lower priority than the producer. Blocks on the queue when idle,
 * consuming CPU only when samples are available.
 */
void task_consumer(void *pvParameters)
{
    (void)pvParameters;

    sensor_sample_t msg;
    uint32_t last_ble_time = 0;

    for (;;)
    {
        /* Block until a sample arrives (or timeout for BLE timer check).
         * Using a timeout instead of portMAX_DELAY allows the BLE report
         * to fire even if no new samples arrive (e.g., sensor error). */
        if (xQueueReceive(g_sample_queue, &msg, pdMS_TO_TICKS(100)) == pdTRUE)
        {
            /* Acquire the buffer mutex before writing to the shared circular buffer. */
            if (xSemaphoreTake(g_buffer_mutex, pdMS_TO_TICKS(50)) == pdTRUE)
            {
                buffer_push(&g_buffers[msg.sensor], msg.filtered);
                xSemaphoreGive(g_buffer_mutex);
            }
            else
            {
                platform_log("[CONS] WARNING: Failed to acquire buffer mutex — sample lost");
            }
        }

        /* Check if it is time to generate a BLE report. */
        uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        if ((now - last_ble_time) >= BLE_REPORT_PERIOD_MS)
        {
            last_ble_time = now;

            /* Lock the buffers before reading for statistics. */
            if (xSemaphoreTake(g_buffer_mutex, pdMS_TO_TICKS(200)) == pdTRUE)
            {
                stats_result_t results[NUM_SENSORS];
                for (uint8_t s = 0; s < NUM_SENSORS; s++) {
                    stats_calculate(&g_buffers[s], &results[s]);
                }
                xSemaphoreGive(g_buffer_mutex);

                ble_adv_build_payload(&results[SENSOR_TEMPERATURE],
                                      &results[SENSOR_HUMIDITY],
                                      &results[SENSOR_CO2],
                                      now);
                ble_adv_send_report();
            }
        }
    }
}
```

**Priority:** `CONSUMER_TASK_PRIORITY = tskIDLE_PRIORITY + 1`

---

## 3. Shared Queue and Buffer Discussion

```c
/* Queue capacity: enough for 3 sensors × 2 report periods of samples
 * before overflow — gives the consumer headroom to handle short spikes. */
#define SAMPLE_QUEUE_LENGTH   60U

/* Initialisation (called from main before starting the scheduler): */
g_sample_queue  = xQueueCreate(SAMPLE_QUEUE_LENGTH, sizeof(sensor_sample_t));
g_buffer_mutex  = xSemaphoreCreateMutex();

assert(g_sample_queue  != NULL);
assert(g_buffer_mutex  != NULL);
```

**Queue vs. global array:**  
Using a FreeRTOS queue instead of a raw global array provides:
- Thread-safe atomic message passing (no explicit mutex for the queue itself).
- Built-in blocking semantics for the consumer.
- Automatic backpressure detection via `xQueueSend` return value.

**Buffer mutex:**  
The circular buffers are separate from the queue.  Both the consumer (writer)
and the BLE report section (reader) access them.  A mutex ensures that a
statistics calculation never reads a partially-written buffer.

---

## 4. Mutex Usage

```c
static SemaphoreHandle_t g_buffer_mutex;

/* Pattern for safe buffer access: */
if (xSemaphoreTake(g_buffer_mutex, pdMS_TO_TICKS(50)) == pdTRUE)
{
    buffer_push(&g_buffers[s], msg.filtered);   /* or stats_calculate() */
    xSemaphoreGive(g_buffer_mutex);
}
else
{
    /* Timeout — log and skip.  Never block indefinitely in a real-time task. */
    platform_log("[CONS] Mutex timeout — operation skipped");
}
```

**Timeout discipline:**  
Never use `portMAX_DELAY` on a mutex in a real-time task.  A finite timeout
(50–200 ms depending on the task's deadline) allows the system to log the
failure and recover rather than deadlocking silently.

---

## 5. Semaphore / Event Logic

For the BLE report trigger, an alternative to a tick-based check is a
`TimerHandle_t` (FreeRTOS software timer) that signals the consumer:

```c
static TimerHandle_t g_ble_timer;
static SemaphoreHandle_t g_ble_semaphore;

/* Timer callback — runs in timer daemon context, must not block: */
void ble_timer_callback(TimerHandle_t xTimer)
{
    (void)xTimer;
    /* Signal the consumer that it is time to generate a BLE report.
     * xSemaphoreGiveFromISR-style give is appropriate here because the
     * timer daemon task context is similar to a deferred interrupt. */
    xSemaphoreGive(g_ble_semaphore);
}

/* In task_consumer, replace the tick-based check with: */
if (xSemaphoreTake(g_ble_semaphore, 0) == pdTRUE)
{
    /* BLE report time — compute stats and send. */
}

/* Initialisation: */
g_ble_semaphore = xSemaphoreCreateBinary();
g_ble_timer     = xTimerCreate("BLE", pdMS_TO_TICKS(BLE_REPORT_PERIOD_MS),
                               pdTRUE,   /* auto-reload */
                               NULL, ble_timer_callback);
xTimerStart(g_ble_timer, 0);
```

---

## 6. Race Condition Definition

A **race condition** is a situation where the correctness of a program depends
on the relative ordering of two or more concurrent operations that access shared
state, and at least one of those operations is a write.

**Example in this firmware without a mutex:**

```
Consumer task (lower priority):           Producer task (higher priority):
reads g_buffers[TEMP].data[3] = 24.5     [preempts consumer here]
                                          writes g_buffers[TEMP].data[3] = 27.1
                                          increments g_buffers[TEMP].head
consumer reads g_buffers[TEMP].head      ← stale head observed!
```

The consumer sees the old head value but the new data value, corrupting the
statistics calculation.  On Cortex-M (32-bit), a single `float` read/write is
not atomic.  A multi-byte struct like `circular_buffer_t` is never atomic.

---

## 7. Race Condition Solution

All accesses to `g_buffers[]` are guarded by `g_buffer_mutex` (see Section 4).

**Rule:** Any task that reads or writes any field of any `circular_buffer_t`
must hold `g_buffer_mutex` for the entire duration of the operation (both the
data write and the head/count update together).

This guarantees that:
- The producer never writes a buffer while the consumer is reading it for stats.
- The consumer never reads a buffer while the producer is mid-write.
- No other task (e.g., a future logging task) can observe a partial update.

---

## 8. Slow Consumer Scenario

**Scenario:**  
BLE `ble_adv_build_payload()` on a real BLE stack may involve significant
processing (encryption, CRC, DMA setup).  If this takes longer than
`SAMPLE_PERIOD_MS` (1 second), the producer will generate samples faster than
the consumer can process them.

**What happens:**  
The sample queue fills up.  `xQueueSend(..., 0)` begins returning `pdFALSE`
for each producer call while the consumer is busy.  The producer logs a
`DROPPED` warning per missed sample but continues running normally.

```
[T=031050] [PROD] WARNING: Queue full — sample DROPPED for sensor 0
[T=031050] [PROD] WARNING: Queue full — sample DROPPED for sensor 1
[T=031050] [PROD] WARNING: Queue full — sample DROPPED for sensor 2
[T=032050] [PROD] WARNING: Queue full — sample DROPPED for sensor 0
...
[T=033110] [CONS] BLE report complete. Queue depth: 0.  (consumer caught up)
```

The system recovers automatically once the BLE operation completes and the
consumer drains the queue.

---

## 9. Logging Example for Overflow / Backpressure

```c
/* In the producer task, after a failed xQueueSend: */
static uint32_t s_dropped_count = 0;
s_dropped_count++;

if ((s_dropped_count % 10) == 1) {
    /* Log once per 10 drops to avoid flooding the output. */
    platform_log("[PROD] Backpressure: %lu samples dropped (queue depth: %u/%u)",
                 (unsigned long)s_dropped_count,
                 (unsigned)uxQueueMessagesWaiting(g_sample_queue),
                 SAMPLE_QUEUE_LENGTH);
}

/* In the consumer task, after each successful xQueueReceive: */
UBaseType_t queue_depth = uxQueueMessagesWaiting(g_sample_queue);
if (queue_depth > (SAMPLE_QUEUE_LENGTH / 2)) {
    platform_log("[CONS] Queue at %u%% capacity — consumer may be lagging",
                 (unsigned)((queue_depth * 100) / SAMPLE_QUEUE_LENGTH));
}
```

---

## 10. Design Decision: What Happens to Old vs. New Data

**Policy applied: DROP OLDEST when the queue is full.**

This is implemented by `xQueueSend(..., 0)` on the producer:
when the queue is full, the oldest unprocessed sample is **not** removed — the
**newest sample is discarded** (the producer simply does not enqueue it).

An alternative is `xQueueOverwrite()`, which replaces the oldest entry (only
valid for length-1 queues) or requires a custom implementation.

**Why prefer dropping the newest over blocking:**
- Blocking the producer (using `portMAX_DELAY`) would cause the 1 Hz sample
  cadence to slip.  Missing a sample deadline is worse for a real-time system
  than losing one individual reading.
- Blocking could cause priority inversion if the consumer blocks on other shared
  resources (e.g., a SPI flash log).

**Why prefer dropping new over dropping old:**  
Dropping the newest sample (failing silently on send) is safer than a complex
"overwrite oldest" ring design on the queue, which would require careful
synchronisation between `xQueueReceive` and a custom "overwrite" path.
Statistical impact: losing 1 sample out of 30 changes the statistics by ≤ 3%.

---

## 11. Why This Policy Was Chosen

In environmental sensing the **most recent data is always the most relevant**.
However, in this specific case the 30-second statistics window means that even
if 2–3 samples are dropped during a brief BLE transmission, the statistics
computed from the remaining 27–28 samples are still representative.

The chosen policy:
1. **Guarantees 1 Hz producer cadence** — no drift in sensor timing.
2. **Guarantees BLE reports are never delayed by queue blocking.**
3. **Recovers automatically** — once the consumer finishes BLE work, new
   samples flow freely again.
4. **Is observable** — backpressure is logged so an engineer can identify
   slow consumer scenarios in production logs.

If the system operated in a safety-critical or regulatory context (e.g., air
quality monitoring for OSHA compliance), the policy would change: blocking + a
hardware watchdog would be appropriate, and the consumer's BLE cycle time would
need to be bounded and tested against the 1 Hz sample rate.

---

## Task Setup (FreeRTOS main)

```c
int main(void)
{
    platform_init();
    sensors_init();

    /* Initialise all per-sensor modules (same as non-RTOS version). */
    for (uint8_t s = 0; s < NUM_SENSORS; s++) {
        filter_init(&g_filters[s]);
        buffer_init(&g_buffers[s]);
    }
    ble_adv_init();

    /* Create shared IPC primitives. */
    g_sample_queue = xQueueCreate(SAMPLE_QUEUE_LENGTH, sizeof(sensor_sample_t));
    g_buffer_mutex = xSemaphoreCreateMutex();
    configASSERT(g_sample_queue && g_buffer_mutex);

    /* Create tasks. */
    xTaskCreate(task_producer, "Producer", 512, NULL, PRODUCER_TASK_PRIORITY, NULL);
    xTaskCreate(task_consumer, "Consumer", 1024, NULL, CONSUMER_TASK_PRIORITY, NULL);

    /* Start the FreeRTOS scheduler — never returns. */
    vTaskStartScheduler();

    /* Unreachable. */
    for (;;) {}
}
```
