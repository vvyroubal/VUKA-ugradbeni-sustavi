/*
 * race.c -- Lab 5, part 2: a race condition and its fix.
 *
 * Two tasks of equal priority each add 1 to s_shared_counter RACE_ITER
 * times; every RACE_YIELD_EVERY-th time they switch tasks on purpose
 * between the read and the write. run_race() does this twice, without
 * and with s_race_mutex, and prints how many increments were lost.
 *
 * What you write (manual, task T2):
 *   TODO 2  guard read-yield-write with s_race_mutex (second run only)
 */
#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"

#include "lab5.h"

static const char *TAG = "lab5";

#define RACE_ITER             100000
#define RACE_YIELD_EVERY        1000
#define RACE_PRIO                  4
#define RACE_STACK_BYTES        2048

static SemaphoreHandle_t s_race_mutex;
static volatile uint32_t s_shared_counter;
static volatile bool s_use_mutex;
static volatile bool s_start;
static volatile bool s_done[2];

static void race_worker(void *arg)
{
    int id = (int)(intptr_t)arg;

    /* Wait until race_once() has created both workers, so that they
     * start together. */
    while (!s_start) {
        vTaskDelay(1);
    }

    for (int i = 0; i < RACE_ITER; i++) {
        /* TODO 2 (T2): when s_use_mutex is true, make the read,
         * the yield and the write below one critical section with
         * s_race_mutex: xSemaphoreTake (timeout portMAX_DELAY),
         * then xSemaphoreGive. When s_use_mutex is false, leave
         * them unprotected. */

        uint32_t tmp = s_shared_counter;      /* read */
        if (i % RACE_YIELD_EVERY == 0) {
            taskYIELD();                      /* other task runs */
        }
        s_shared_counter = tmp + 1;           /* write */
    }

    s_done[id] = true;
    vTaskDelete(NULL);
}

/* One run of both workers; returns the number of lost increments. */
static uint32_t race_once(bool use_mutex)
{
    s_shared_counter = 0;
    s_use_mutex = use_mutex;
    s_start = false;
    s_done[0] = false;
    s_done[1] = false;

    xTaskCreate(race_worker, "lab5_race0", RACE_STACK_BYTES,
                (void *)(intptr_t)0, RACE_PRIO, NULL);
    xTaskCreate(race_worker, "lab5_race1", RACE_STACK_BYTES,
                (void *)(intptr_t)1, RACE_PRIO, NULL);
    s_start = true;

    while (!s_done[0] || !s_done[1]) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return 2u * RACE_ITER - s_shared_counter;
}

void run_race(void)
{
    ESP_LOGI(TAG, "T2: race");
    s_race_mutex = xSemaphoreCreateMutex();

    ESP_LOGI(TAG, "LAB5 OK race_lost=%u (no mutex)",
             (unsigned)race_once(false));
    ESP_LOGI(TAG, "LAB5 OK race_lost=%u (mutex)",
             (unsigned)race_once(true));
}
