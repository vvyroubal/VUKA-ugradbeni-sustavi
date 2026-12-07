/*
 * Lab 4 -- ADC noise, two-point calibration, PWM (starter)
 *
 * Takes 1000 ADC samples of one input, prints their histogram, mean
 * and standard deviation and the calibrated voltage, then sweeps the
 * PWM duty of the LED on GPIO8 up and down ("breathing").
 *
 *   TODO 1 (manual T1): standard deviation and the 16-bin histogram
 *   TODO 2 (manual T2): two-point calibration of the mean, in volts
 *   TODO 3 (manual T3): one step of the PWM duty sweep
 */
#include <math.h>
#include <stdio.h>

#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/ledc.h"

#include "lab_adc.h"

static const char *TAG = "lab4";

/* --------------------- Part 1: histogram ---------------------- */

#define NUM_SAMPLES 1000
#define NUM_BINS      16
/* cap the widest histogram bar's printed width */
#define HIST_MAX_STARS 40

static int s_samples[NUM_SAMPLES];

/* --------------- Part 2: two-point calibration ---------------- */

/* 12-bit codes 0..4095 span 0..2500 mV (ADC_ATTEN_DB_12) */
#define ADC_FULLSCALE_MV 2500.0
#define ADC_MAX_RAW      4095

/* ------------------------ Part 3: PWM ------------------------- */

#define PWM_GPIO          GPIO_NUM_8
#define PWM_FREQ_HZ       5000
#define PWM_DUTY_BITS     10    /* duty resolution in bits */
#define PWM_MAX_DUTY      ((1 << PWM_DUTY_BITS) - 1)
#define PWM_UPDATE_HZ     50    /* pwm_sweep_cb() calls per s */
#define PWM_UPDATE_PERIOD_US (1000000 / PWM_UPDATE_HZ)
#define PWM_SWEEP_STEPS   100   /* steps from 0 to max (or back) */
#define PWM_STEP          (PWM_MAX_DUTY / PWM_SWEEP_STEPS)

static esp_timer_handle_t s_pwm_timer;
/* written by the timer callback, read by app_main's loop */
static volatile int s_pwm_duty = 0;
static volatile int s_pwm_dir = 1;

/* Called PWM_UPDATE_HZ times per second by esp_timer. */
static void pwm_sweep_cb(void *arg)
{
    (void)arg;

    /* TODO 3 (T3): move s_pwm_duty by PWM_STEP in the direction
     * s_pwm_dir (+1 up, -1 down). At either end of 0..PWM_MAX_DUTY
     * clamp it to that end and reverse s_pwm_dir. Then give the new
     * duty to LEDC_CHANNEL_0 (driver/ledc.h: ledc_set_duty, then
     * ledc_update_duty). */
}

static esp_err_t pwm_init_and_start(void)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = PWM_DUTY_BITS,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = PWM_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ledc_timer_config failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    ledc_channel_config_t chan_cfg = {
        .gpio_num = PWM_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    err = ledc_channel_config(&chan_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ledc_channel_config failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    const esp_timer_create_args_t timer_args = {
        .callback = &pwm_sweep_cb,
        .name = "pwm_sweep",
    };
    err = esp_timer_create(&timer_args, &s_pwm_timer);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_timer_create failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    return esp_timer_start_periodic(s_pwm_timer,
                                    PWM_UPDATE_PERIOD_US);
}

/* -------------------------- app_main -------------------------- */

void app_main(void)
{
    ESP_LOGI(TAG, "Ugradbeni racunalni sustavi -- Lab 4");

    ESP_ERROR_CHECK(lab_adc_init());

    /* --- Part 1: sample + histogram + mean/sd --- */

    int raw_min = ADC_MAX_RAW;
    int raw_max = 0;
    long sum = 0;

    for (int i = 0; i < NUM_SAMPLES; i++) {
        int raw = 0;
        ESP_ERROR_CHECK(lab_adc_read_raw(&raw));
        s_samples[i] = raw;
        sum += raw;
        if (raw < raw_min) {
            raw_min = raw;
        }
        if (raw > raw_max) {
            raw_max = raw;
        }
    }

    double mean = (double)sum / NUM_SAMPLES;
    double sd = 0.0;
    int bin_counts[NUM_BINS] = {0};
    double bin_width = (raw_max > raw_min)
        ? (double)(raw_max - raw_min) / NUM_BINS
        : 1.0;

    /* TODO 1 (T1): sd = standard deviation of s_samples[] around
     * mean, dividing by NUM_SAMPLES (manual T1; sqrt from math.h).
     * bin_counts[b] = number of samples in bin b, where bin b is
     * [raw_min + b * bin_width, raw_min + (b + 1) * bin_width);
     * the sample equal to raw_max goes into the last bin. */

    int max_count = 0;
    for (int b = 0; b < NUM_BINS; b++) {
        if (bin_counts[b] > max_count) {
            max_count = bin_counts[b];
        }
    }

    printf("Lab 4 -- ADC raw histogram "
           "(%d samples, %d bins, range %d..%d)\n",
           NUM_SAMPLES, NUM_BINS, raw_min, raw_max);
    for (int b = 0; b < NUM_BINS; b++) {
        double lo = raw_min + bin_width * b;
        double hi = lo + bin_width;
        int stars = bin_counts[b];
        if (max_count > HIST_MAX_STARS) {
            stars = (bin_counts[b] * HIST_MAX_STARS) / max_count;
        }
        printf("[%6.1f, %6.1f) | ", lo, hi);
        for (int s = 0; s < stars; s++) {
            putchar('#');
        }
        printf(" (%d)\n", bin_counts[b]);
    }

    ESP_LOGI(TAG, "LAB4 OK mean=%.1f sd=%.1f", mean, sd);

    /* --- Part 2: two-point calibration --- */

    double voltage_v = 0.0;

    /* TODO 2 (T2): voltage_v = mean corrected with the two-point
     * calibration (manual T2): first CONFIG_LAB4_CAL_OFFSET, then
     * CONFIG_LAB4_CAL_GAIN_PPM (main/Kconfig.projbuild), converted
     * from codes to volts with ADC_FULLSCALE_MV and ADC_MAX_RAW. */

    ESP_LOGI(TAG, "LAB4 OK volt=%.3f", voltage_v);

    /* --- Part 3: PWM breathing LED --- */

    ESP_ERROR_CHECK(pwm_init_and_start());
    ESP_LOGI(TAG, "LAB4 OK pwm=running");

    /* One line at every reversal of the duty sweep. */
    int last_dir = s_pwm_dir;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (s_pwm_dir != last_dir) {
            last_dir = s_pwm_dir;
            ESP_LOGI(TAG, "LAB4 OK pwm_dir=%d", last_dir);
        }
    }
}
