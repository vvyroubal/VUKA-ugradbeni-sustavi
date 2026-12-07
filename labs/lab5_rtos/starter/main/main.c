/*
 * main.c -- Lab 5: FreeRTOS tasks, queues and locks.
 *
 * Runs the three parts of the lab one after another, in one image:
 *   run_pipeline()   pipeline.c   T1: queues between tasks   TODO 1a, 1b
 *   run_race()       race.c       T2: race condition, mutex  TODO 2a, 2b
 *   run_inversion()  inversion.c  T3: priority inversion     TODO 3
 * One run takes about 22 s. This file stays as it is.
 */
#include "esp_log.h"

#include "lab5.h"

static const char *TAG = "lab5";

void app_main(void)
{
    ESP_LOGI(TAG, "Ugradbeni racunalni sustavi -- Lab 5");

    run_pipeline();
    run_race();
    run_inversion();

    ESP_LOGI(TAG, "LAB5 done");
}
