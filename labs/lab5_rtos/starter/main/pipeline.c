/*
 * pipeline.c -- Lab 5, part 1: sensor -> processing -> logger.
 *
 * sensor_task (prio 5, exactly 10 Hz) --s_raw_q--> processing_task
 * (prio 4, average of the last 8 samples) --s_avg_q--> logger_task
 * (prio 3, one line per second). run_pipeline() lets the three tasks
 * run for 20 s, prints their stack high-water marks and the number of
 * dropped samples, and deletes them.
 *
 * What you write (manual, task T1):
 *   TODO 1a  sensor_task sends every sample into s_raw_q, timeout 0
 *   TODO 1b  processing_task waits for the next sample in s_raw_q
 */
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"

#include "bme280.h"
#include "lab5.h"

static const char *TAG = "lab5";

#define PIPELINE_RUN_MS        20000   /* how long part 1 runs */
#define SENSOR_PERIOD_MS         100   /* 10 Hz */
#define SENSOR_PRIO                5
#define PROCESSING_PRIO            4
#define LOGGER_PRIO                3
#define TASK_STACK_BYTES        4096
#define QUEUE_DEPTH                4
#define MOVING_AVG_WINDOW          8
#define LOG_EVERY_N               10   /* 10 averages/s -> 1 line/s */

static QueueHandle_t s_raw_q;   /* sensor -> processing, float (degC) */
static QueueHandle_t s_avg_q;   /* processing -> logger, float (degC) */
static unsigned s_dropped;      /* samples lost to a full s_raw_q */

static void sensor_task(void *arg)
{
    (void)arg;
    TickType_t next = xTaskGetTickCount();
    for (;;) {
        float temp_c = 0.0f;
        bme280_read(&temp_c, NULL, NULL);

        /* TODO 1a (T1): send temp_c into s_raw_q with xQueueSend(),
         * timeout 0; if it fails (queue full), add 1 to s_dropped:
         * the sample is lost, the sensor keeps its period. */

        vTaskDelayUntil(&next, pdMS_TO_TICKS(SENSOR_PERIOD_MS));
    }
}

static void processing_task(void *arg)
{
    (void)arg;
    float ring[MOVING_AVG_WINDOW] = {0};
    float sum = 0.0f;
    int idx = 0;
    int count = 0;

    for (;;) {
        float raw = 0.0f;

        /* TODO 1b (T1): wait for the next sample in s_raw_q --
         * xQueueReceive() into raw, timeout portMAX_DELAY (as in
         * logger_task below). Then delete the vTaskDelay() line:
         * it only keeps the unfinished starter from spinning. */
        vTaskDelay(pdMS_TO_TICKS(SENSOR_PERIOD_MS));

        if (count < MOVING_AVG_WINDOW) {
            count++;
        } else {
            sum -= ring[idx];
        }
        ring[idx] = raw;
        sum += raw;
        idx = (idx + 1) % MOVING_AVG_WINDOW;

        float avg = sum / (float)count;
        xQueueSend(s_avg_q, &avg, portMAX_DELAY);
    }
}

static void logger_task(void *arg)
{
    (void)arg;
    int n = 0;

    for (;;) {
        float avg;
        /* blocked here (no CPU used) until an average arrives */
        xQueueReceive(s_avg_q, &avg, portMAX_DELAY);

        n++;
        if (n % LOG_EVERY_N == 0) {
            ESP_LOGI(TAG, "LAB5 OK avg=%.1f", avg);
        }
    }
}

void run_pipeline(void)
{
    ESP_LOGI(TAG, "T1: pipeline, %d s", PIPELINE_RUN_MS / 1000);
    ESP_ERROR_CHECK(bme280_init());

    s_raw_q = xQueueCreate(QUEUE_DEPTH, sizeof(float));
    s_avg_q = xQueueCreate(QUEUE_DEPTH, sizeof(float));

    TaskHandle_t sensor, processing, logger;
    xTaskCreate(sensor_task, "lab5_sensor", TASK_STACK_BYTES, NULL,
                SENSOR_PRIO, &sensor);
    xTaskCreate(processing_task, "lab5_proc", TASK_STACK_BYTES, NULL,
                PROCESSING_PRIO, &processing);
    xTaskCreate(logger_task, "lab5_logger", TASK_STACK_BYTES, NULL,
                LOGGER_PRIO, &logger);

    vTaskDelay(pdMS_TO_TICKS(PIPELINE_RUN_MS));

    /* high-water mark: the fewest stack bytes each task ever left free */
    ESP_LOGI(TAG, "LAB5 OK hwm_sensor=%u",
             (unsigned)uxTaskGetStackHighWaterMark(sensor));
    ESP_LOGI(TAG, "LAB5 OK hwm_processing=%u",
             (unsigned)uxTaskGetStackHighWaterMark(processing));
    ESP_LOGI(TAG, "LAB5 OK hwm_logger=%u",
             (unsigned)uxTaskGetStackHighWaterMark(logger));
    ESP_LOGI(TAG, "LAB5 OK dropped=%u", s_dropped);

    /* This task (app_main, priority 1) runs only while all three are
     * blocked, so they can be deleted here without being interrupted
     * halfway through their work. */
    vTaskDelete(sensor);
    vTaskDelete(processing);
    vTaskDelete(logger);
}
