/*
 * Lab 6 -- MQTT over TLS (starter)
 *
 * Connects to the course broker over TLS and publishes one sensor sample
 * as JSON every 2 s. Network, sensor, event handler and the wait for the
 * connection are given.
 *
 * What you write (manual, tasks T1 and T2):
 *   TODO 1 (T1)  client configuration with TLS, then init, register, start
 *   TODO 2 (T1)  log "LAB6 OK connected=1" when the client connects
 *   TODO 3 (T2)  JSON payload, publish with qos 1, count and log it
 */
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "protocol_examples_common.h"
#include "mqtt_client.h"

#include "bme280.h"

static const char *TAG = "lab6";

/* CA certificate from main/certs/ca.crt, embedded at build time
 * (EMBED_TXTFILES in main/CMakeLists.txt). */
extern const uint8_t ca_crt_start[] asm("_binary_ca_crt_start");
extern const uint8_t ca_crt_end[]   asm("_binary_ca_crt_end");

#define TELEMETRY_TOPIC     "demo/sensors/telemetry"
#define PUBLISH_PERIOD_MS   2000

static EventGroupHandle_t s_events;
#define CONNECTED_BIT       BIT0

/* Called by the esp-mqtt task for every client event. */
static void mqtt_event_handler(void *arg, esp_event_base_t base,
                               int32_t event_id, void *event_data)
{
    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        /* TODO 2: log "LAB6 OK connected=1" (ESP_LOGI with TAG). */
        xEventGroupSetBits(s_events, CONNECTED_BIT);
        break;
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "mqtt disconnected");
        break;
    default:
        break;
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ESP_LOGI(TAG, "Ugradbeni racunalni sustavi -- Lab 6: "
                  "bringing up network");
    ESP_ERROR_CHECK(example_connect());     /* DHCP: 10.0.2.15 in QEMU */
    ESP_ERROR_CHECK(bme280_init());
    s_events = xEventGroupCreate();

    /* TODO 1: create the MQTT client `client` and start it (manual, T1).
     *   - esp_mqtt_client_config_t: broker URI "mqtts://" + the Kconfig
     *     option CONFIG_LAB6_BROKER_HOST + ":8883", and the embedded CA
     *     (ca_crt_start, ca_crt_end above) in cfg.broker.verification
     *   - esp_mqtt_client_init(), then esp_mqtt_client_register_event()
     *     with mqtt_event_handler, then esp_mqtt_client_start() */
    (void)mqtt_event_handler;   /* delete this line in TODO 1 */

    ESP_LOGI(TAG, "waiting for the broker");
    xEventGroupWaitBits(s_events, CONNECTED_BIT, pdFALSE, pdTRUE,
                        portMAX_DELAY);

    int published = 0;
    for (;;) {
        float temp_c, press_hpa, hum_pct;
        if (bme280_read(&temp_c, &press_hpa, &hum_pct) == ESP_OK) {
            /* TODO 3: publish this sample (manual, T2).
             *   - JSON with "seq" (published + 1), "temp_c", "press_hpa",
             *     "hum_pct", one decimal each (snprintf)
             *   - esp_mqtt_client_publish() to TELEMETRY_TOPIC, qos 1
             *   - if it returns msg_id >= 0: count it in `published` and
             *     log "LAB6 OK published=<published>" */
            (void)published;    /* delete this line in TODO 3 */
        }
        vTaskDelay(pdMS_TO_TICKS(PUBLISH_PERIOD_MS));
    }
}
