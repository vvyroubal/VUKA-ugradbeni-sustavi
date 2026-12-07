/*
 * lab_adc_oneshot.c -- the real ADC (board build only; nothing to
 * change here). Implements lab_adc.h with ESP-IDF's adc_oneshot
 * driver: ADC1 channel 0 (GPIO0), 12-bit codes 0..4095,
 * ADC_ATTEN_DB_12 (input range about 0..2.5 V).
 *
 * The QEMU build uses the simulated samples of component adc_sim
 * instead, and this file compiles to nothing.
 */
#include "sdkconfig.h"
#if !CONFIG_LAB_SIM_ADC

#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "lab_adc.h"

static const char *TAG = "lab_adc_oneshot";

#define LAB_ADC_UNIT     ADC_UNIT_1
#define LAB_ADC_CHANNEL  ADC_CHANNEL_0   /* GPIO0 on ESP32-C3 */
#define LAB_ADC_ATTEN    ADC_ATTEN_DB_12
#define LAB_ADC_BITWIDTH ADC_BITWIDTH_12

static adc_oneshot_unit_handle_t s_adc_handle;

esp_err_t lab_adc_init(void)
{
    adc_oneshot_unit_init_cfg_t init_cfg = {
        .unit_id = LAB_ADC_UNIT,
    };
    esp_err_t err = adc_oneshot_new_unit(&init_cfg, &s_adc_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "adc_oneshot_new_unit failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = LAB_ADC_ATTEN,
        .bitwidth = LAB_ADC_BITWIDTH,
    };
    err = adc_oneshot_config_channel(s_adc_handle, LAB_ADC_CHANNEL,
                                     &chan_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "adc_oneshot_config_channel failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG,
        "ADC1 channel 0 (GPIO0) ready, 12-bit, ADC_ATTEN_DB_12");
    return ESP_OK;
}

esp_err_t lab_adc_read_raw(int *raw)
{
    return adc_oneshot_read(s_adc_handle, LAB_ADC_CHANNEL, raw);
}

#endif /* !CONFIG_LAB_SIM_ADC */
