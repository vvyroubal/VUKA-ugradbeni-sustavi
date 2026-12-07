/*
 * inversion.c -- Lab 5, part 3: priority inversion, measured.
 *
 * low_task (prio 2) takes a lock at 20 ms and computes for LOW_HOLD_MS;
 * medium_task (prio 3) computes from 30 ms for MEDIUM_HOG_MS without
 * the lock; high_task (prio 5) waits for the lock from 40 ms and
 * measures how long. run_inversion() does this with a binary semaphore,
 * then with a mutex, and prints both waits in microseconds.
 *
 * What you write (manual, task T3):
 *   TODO 3  create both locks: s_inv_sem (given once) and s_inv_mutex
 */
#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "lab5.h"

static const char *TAG = "lab5";

#define LOW_PRIO                   2
#define MEDIUM_PRIO                3
#define HIGH_PRIO                  5
#define INV_STACK_BYTES         2048

#define LOW_START_MS              20   /* ms after the tasks are created */
#define MEDIUM_START_MS           30
#define HIGH_START_MS             40
#define LOW_HOLD_MS               50
#define MEDIUM_HOG_MS            200

static SemaphoreHandle_t s_inv_sem;     /* run 1: binary semaphore */
static SemaphoreHandle_t s_inv_mutex;   /* run 2: mutex */
static SemaphoreHandle_t s_lock;        /* the one used in this run */

static volatile bool s_low_done, s_medium_done, s_high_done;
static volatile int64_t s_block_us;

/* low_task sets LOW_HOLDS_BIT as soon as it holds the lock */
#define LOW_HOLDS_BIT (1u << 0)
static EventGroupHandle_t s_inv_ev;

/* Until TODO 3 the locks are NULL: then take/give do nothing. */
static void lock_take(void)
{
    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }
}

static void lock_give(void)
{
    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }
}

/* Keeps the CPU busy for `ms` of wall-clock time; time spent
 * preempted counts too. Only a higher-priority task can interrupt it. */
static void busy_wait_ms(uint32_t ms)
{
    int64_t start = esp_timer_get_time();
    while (esp_timer_get_time() - start < (int64_t)ms * 1000) {
    }
}

/* Waits until low_task holds the lock (at LOW_START_MS), then until
 * `start_ms`, so that a QEMU stall cannot change the order. */
static void start_after_low_takes(uint32_t start_ms)
{
    xEventGroupWaitBits(s_inv_ev, LOW_HOLDS_BIT, pdFALSE, pdTRUE,
                        portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(start_ms - LOW_START_MS));
}

static void low_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(LOW_START_MS));
    lock_take();
    xEventGroupSetBits(s_inv_ev, LOW_HOLDS_BIT);
    busy_wait_ms(LOW_HOLD_MS);
    lock_give();

    s_low_done = true;
    vTaskDelete(NULL);
}

static void medium_task(void *arg)
{
    (void)arg;
    start_after_low_takes(MEDIUM_START_MS);
    busy_wait_ms(MEDIUM_HOG_MS);      /* never touches the lock */

    s_medium_done = true;
    vTaskDelete(NULL);
}

static void high_task(void *arg)
{
    (void)arg;
    start_after_low_takes(HIGH_START_MS);

    int64_t t0 = esp_timer_get_time();
    lock_take();
    s_block_us = esp_timer_get_time() - t0;
    lock_give();

    s_high_done = true;
    vTaskDelete(NULL);
}

/* One run of the three tasks with `lock`; returns high_task's wait. */
static int64_t inversion_once(SemaphoreHandle_t lock)
{
    s_lock = lock;
    s_low_done = false;
    s_medium_done = false;
    s_high_done = false;
    xEventGroupClearBits(s_inv_ev, LOW_HOLDS_BIT);

    xTaskCreate(low_task, "lab5_inv_lo", INV_STACK_BYTES, NULL,
                LOW_PRIO, NULL);
    xTaskCreate(medium_task, "lab5_inv_med", INV_STACK_BYTES, NULL,
                MEDIUM_PRIO, NULL);
    xTaskCreate(high_task, "lab5_inv_hi", INV_STACK_BYTES, NULL,
                HIGH_PRIO, NULL);

    while (!s_low_done || !s_medium_done || !s_high_done) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return s_block_us;
}

void run_inversion(void)
{
    ESP_LOGI(TAG, "T3: priority inversion");
    s_inv_ev = xEventGroupCreate();

    /* TODO 3 (T3): create both locks before the two runs below.
     *  - s_inv_sem: xSemaphoreCreateBinary(). A binary semaphore is
     *    created empty, so give it once (xSemaphoreGive) -- otherwise
     *    low_task's first take waits forever.
     *  - s_inv_mutex: xSemaphoreCreateMutex() (created free). */

    ESP_LOGI(TAG, "LAB5 OK inv_sem_us=%lld",
             (long long)inversion_once(s_inv_sem));
    ESP_LOGI(TAG, "LAB5 OK inv_mux_us=%lld",
             (long long)inversion_once(s_inv_mutex));
}
