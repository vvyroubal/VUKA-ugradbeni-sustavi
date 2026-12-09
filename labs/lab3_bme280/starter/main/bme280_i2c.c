/*
 * bme280_i2c.c -- BME280 driver from the datasheet (starter).
 *
 * Ugradbeni racunalni sustavi -- Lab 3: BME280 (I2C)
 *
 * ALL of your Lab 3 code goes into this file (main.c stays as is).
 *
 * Two build variants, the same driver:
 *   build/    (QEMU, CONFIG_LAB3_REG_SIM=y, the default): reg_read()
 *             and reg_write() answer from the simulated BME280
 *             registers (component bme280_regsim) -- QEMU has no
 *             I2C bus. They behave like the sensor: no measurement
 *             before ctrl_meas is written, fixed results after.
 *   build-hw/ (board, sdkconfig.hw, optional): the real sensor on the
 *             I2C bus. reg_read()/reg_write() are given for both.
 *
 * What you write (manual, tasks T1 and T2):
 *   TODO 1a-1d  talk to the sensor through its registers: chip id,
 *               ctrl_hum, ctrl_meas, one burst read of the results
 *   TODO 2a-2b  the temperature: unpack dig_T1..dig_T3 and the
 *               compensation formula (datasheet sec. 4.2.3)
 * Pressure and humidity are given (the manual's optional extra task
 * explains them).
 *
 * How you check it (QEMU): the log prints "calib T: ..." after
 * bme280_init() and "adc: ..." / "int: ..." on the first reading --
 * compare them with the expected values in the manual.
 *
 * Wiring on the board (adjust I2C_SDA_GPIO/I2C_SCL_GPIO if needed):
 *   VDD -> 3V3, GND -> GND, SDA -> GPIO5, SCL -> GPIO6,
 *   SDO -> GND (address 0x76), CSB -> 3V3 (I2C, not SPI).
 */
#include "sdkconfig.h"
#if CONFIG_LAB_SIM_BME280
/* An sdkconfig that still selects the synthetic sensor (bme280_sim,
 * Labs 5 and 6) would hide this driver. */
#error "Lab 3: stale configuration -- delete sdkconfig and build/, then build again"
#endif

#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "bme280.h"
#if CONFIG_LAB3_REG_SIM
#include "bme280_regsim.h"
#endif

static const char *TAG = "bme280_i2c";

#define I2C_SDA_GPIO   GPIO_NUM_5
#define I2C_SCL_GPIO   GPIO_NUM_6
#define I2C_SCL_HZ     100000
#define I2C_TIMEOUT_MS 1000

#if !CONFIG_LAB3_REG_SIM
static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_dev;
#endif
static bme280_calib_t s_calib;
static int32_t s_t_fine;

/* ------------------- register-layer helpers -------------------
 * Given. All traffic with the sensor goes through these two. */

/* Read `len` registers starting at `reg` (the sensor increments the
 * register address by itself: a burst read). */
static esp_err_t reg_read(uint8_t reg, uint8_t *data, size_t len)
{
#if CONFIG_LAB3_REG_SIM
    /* QEMU: no I2C bus -- the simulated register map answers */
    return bme280_regsim_read(reg, data, len);
#else
    /* One I2C transaction: START, address+W, reg, repeated START,
     * address+R, len bytes (NACK on the last), STOP. */
    return i2c_master_transmit_receive(
        s_dev, &reg, 1, data, len, I2C_TIMEOUT_MS);
#endif
}

/* Write one byte `val` to register `reg`. */
static esp_err_t reg_write(uint8_t reg, uint8_t val)
{
#if CONFIG_LAB3_REG_SIM
    return bme280_regsim_write(reg, val);
#else
    /* Register address and value in one write transaction; the
     * sensor stores val at reg. */
    uint8_t buf[2] = { reg, val };
    return i2c_master_transmit(s_dev, buf, sizeof(buf),
                               I2C_TIMEOUT_MS);
#endif
}

/* --------------------- calibration readout -------------------- */

static esp_err_t read_calibration(void)
{
    uint8_t b1[BME280_REG_CALIB00_LEN];
    esp_err_t err = reg_read(BME280_REG_CALIB00, b1, sizeof(b1));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "calib block 1 read failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    uint8_t b2[BME280_REG_CALIB26_LEN];
    err = reg_read(BME280_REG_CALIB26, b2, sizeof(b2));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "calib block 2 read failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    /* TODO 2a (T2): unpack dig_T1, dig_T2, dig_T3 from b1[0..5]
     * (registers 0x88..0x8D, datasheet Table 16). Each is a 16-bit
     * value stored low byte first (the low byte at the lower
     * address). dig_T1 is unsigned, dig_T2 and dig_T3 are signed;
     * the field types in bme280.h (uint16_t, int16_t) take care of
     * that, so cast to the field's type. The first one:
     *   s_calib.dig_T1 = (uint16_t)(b1[1] << 8 | b1[0]);
     */

    /* Given: the pressure and humidity constants (optional extra
     * task in the manual). */
    s_calib.dig_P1 = (uint16_t)(b1[7] << 8 | b1[6]);
    s_calib.dig_P2 = (int16_t)(b1[9] << 8 | b1[8]);
    s_calib.dig_P3 = (int16_t)(b1[11] << 8 | b1[10]);
    s_calib.dig_P4 = (int16_t)(b1[13] << 8 | b1[12]);
    s_calib.dig_P5 = (int16_t)(b1[15] << 8 | b1[14]);
    s_calib.dig_P6 = (int16_t)(b1[17] << 8 | b1[16]);
    s_calib.dig_P7 = (int16_t)(b1[19] << 8 | b1[18]);
    s_calib.dig_P8 = (int16_t)(b1[21] << 8 | b1[20]);
    s_calib.dig_P9 = (int16_t)(b1[23] << 8 | b1[22]);
    s_calib.dig_H1 = b1[25];          /* b1[24] (0xA0) is reserved */
    s_calib.dig_H2 = (int16_t)(b2[1] << 8 | b2[0]);
    s_calib.dig_H3 = b2[2];
    /* H4 = E4[7:0].E5[3:0], H5 = E6[7:0].E5[7:4]: 12-bit, signed */
    s_calib.dig_H4 = (int16_t)((int16_t)(int8_t)b2[3] * 16) |
                     (int16_t)(b2[4] & 0x0F);
    s_calib.dig_H5 = (int16_t)((int16_t)(int8_t)b2[5] * 16) |
                     (int16_t)(b2[4] >> 4);
    s_calib.dig_H6 = (int8_t)b2[6];

    return ESP_OK;
}

/* ------------ Bosch integer compensation formulas --------------
 * Datasheet sec. 4.2.3. t_fine is a shared intermediate:
 * compensate_T() must run first (it sets s_t_fine), then
 * compensate_P()/compensate_H() (which read it).
 * -------------------------------------------------------------- */

static int32_t compensate_T(int32_t adc_T)
{
    (void)adc_T;
    /* TODO 2b (T2): the 32-bit integer formula from datasheet
     * sec. 4.2.3, "BME280_compensate_T_int32". Compute var1 (the
     * linear term, dig_T1/dig_T2) and var2 (the quadratic term,
     * dig_T1/dig_T3), store their sum in s_t_fine, and return the
     * temperature in hundredths of a degree Celsius derived from
     * s_t_fine. Transliterate the datasheet listing exactly --
     * every shift and cast matters.
     *
     * Self-check (BMP280 datasheet, worked example, sec. 3.12):
     * dig_T1=27504, dig_T2=26435, dig_T3=-1000, adc_T=519888
     * must give t_fine=128422 and 2508 (= 25.08 degC). */
    s_t_fine = 0;
    return 0;
}

/* Given: pressure, 64-bit, result in Pa as Q24.8 (Pa * 256). */
static uint32_t compensate_P(int32_t adc_P)
{
    int64_t var1 = (int64_t)s_t_fine - 128000;
    int64_t var2 = var1 * var1 * (int64_t)s_calib.dig_P6;
    var2 = var2 + ((var1 * (int64_t)s_calib.dig_P5) << 17);
    var2 = var2 + (((int64_t)s_calib.dig_P4) << 35);
    var1 = ((var1 * var1 * (int64_t)s_calib.dig_P3) >> 8) +
           ((var1 * (int64_t)s_calib.dig_P2) << 12);
    var1 = (((int64_t)1 << 47) + var1) *
           (int64_t)s_calib.dig_P1 >> 33;
    if (var1 == 0) {
        return 0; /* datasheet guard: no division by zero */
    }
    int64_t p = 1048576 - adc_P;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = ((int64_t)s_calib.dig_P9 * (p >> 13) * (p >> 13)) >> 25;
    var2 = ((int64_t)s_calib.dig_P8 * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((int64_t)s_calib.dig_P7) << 4);
    return (uint32_t)p;
}

/* Given: humidity, result in %RH as Q22.10 (%RH * 1024). */
static uint32_t compensate_H(int32_t adc_H)
{
    int32_t v_x1 = s_t_fine - 76800;
    v_x1 = (((((adc_H << 14) -
               ((int32_t)s_calib.dig_H4 << 20) -
               ((int32_t)s_calib.dig_H5 * v_x1)) + 16384) >> 15) *
            (((((((v_x1 * (int32_t)s_calib.dig_H6) >> 10) *
                 (((v_x1 * (int32_t)s_calib.dig_H3) >> 11) +
                  32768)) >> 10) + 2097152) *
              (int32_t)s_calib.dig_H2 + 8192) >> 14));
    v_x1 = v_x1 - (((((v_x1 >> 15) * (v_x1 >> 15)) >> 7) *
                    (int32_t)s_calib.dig_H1) >> 4);
    v_x1 = (v_x1 < 0) ? 0 : v_x1;
    v_x1 = (v_x1 > 419430400) ? 419430400 : v_x1; /* 100 %RH */
    return (uint32_t)(v_x1 >> 12);
}

/* ----------------------------- API ---------------------------- */

esp_err_t bme280_init(void)
{
    esp_err_t err = ESP_OK;
#if !CONFIG_LAB3_REG_SIM
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = I2C_SDA_GPIO,
        .scl_io_num = I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    err = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_new_master_bus failed: %s",
                 esp_err_to_name(err));
        return err;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = BME280_I2C_ADDR,
        .scl_speed_hz = I2C_SCL_HZ,
    };
    err = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_master_bus_add_device failed: %s",
                 esp_err_to_name(err));
        return err;
    }
#endif

    uint8_t chip_id = 0;
    /* TODO 1a (T1): read one byte from BME280_REG_CHIP_ID (0xD0)
     * into chip_id with reg_read(). If the read fails, ESP_LOGE
     *   "chip-id read failed: %s" (esp_err_to_name(err)), return err.
     * If chip_id is not BME280_CHIP_ID_VALUE (0x60), ESP_LOGE
     *   "unexpected chip id 0x%02X (want 0x%02X)" and return
     *   ESP_ERR_NOT_FOUND (a BMP280, for one, answers 0x58). */

    err = read_calibration();
    if (err != ESP_OK) {
        return err;
    }
    /* T2 check: the unpacked constants (expected values for the
     * simulated registers: manual, task T2) */
    ESP_LOGI(TAG, "calib T: %u %d %d", s_calib.dig_T1,
             s_calib.dig_T2, s_calib.dig_T3);
    ESP_LOGI(TAG, "calib P: %u %d %d %d %d %d %d %d %d",
             s_calib.dig_P1, s_calib.dig_P2, s_calib.dig_P3,
             s_calib.dig_P4, s_calib.dig_P5, s_calib.dig_P6,
             s_calib.dig_P7, s_calib.dig_P8, s_calib.dig_P9);
    ESP_LOGI(TAG, "calib H: %u %d %u %d %d %d", s_calib.dig_H1,
             s_calib.dig_H2, s_calib.dig_H3, s_calib.dig_H4,
             s_calib.dig_H5, s_calib.dig_H6);

    /* TODO 1b (T1): humidity oversampling x1. Write BME280_OSRS_X1
     * to ctrl_hum (BME280_REG_CTRL_HUM, 0xF2) with reg_write(); if
     * the write fails, log it and return err. It must come before
     * the first ctrl_meas write (TODO 1c): a ctrl_hum value takes
     * effect only with the next ctrl_meas write (datasheet sec.
     * 5.4.3). */
    (void)reg_write;    /* delete this line when you write TODO 1b */

    ESP_LOGI(TAG,
             "BME280 found (chip id 0x%02X), calibration loaded",
             chip_id);
    return ESP_OK;
}

esp_err_t bme280_read(float *temp_c, float *press_hpa,
                      float *hum_pct)
{
    esp_err_t err = ESP_OK;

    /* TODO 1c (T1): start one measurement. Compose the ctrl_meas
     * value from its three fields (datasheet sec. 5.4.5):
     *   bits 7:5  osrs_t (temperature): BME280_OSRS_X1
     *   bits 4:2  osrs_p (pressure):    BME280_OSRS_X1
     *   bits 1:0  mode:                 BME280_MODE_FORCED
     * (shift each constant into place and OR them together), write
     * it to BME280_REG_CTRL_MEAS with reg_write(); if the write
     * fails, log it and return err. */

    /* Given: wait until the conversion is done. Forced-mode
     * conversion for x1/x1/x1 oversampling takes at most 9.3 ms
     * (datasheet sec. 9.1); poll the "measuring" status bit rather
     * than trusting a single guessed delay. Sleep at least one tick
     * between checks: at CONFIG_FREERTOS_HZ=100 a tick is 10 ms, a
     * shorter delay rounds down to 0 ticks, and vTaskDelay(0) does
     * not sleep at all. Ten checks wait at least 90 ms. */
    bool done = false;
    for (int i = 0; i < 10; i++) {
        uint8_t status = 0;
        err = reg_read(BME280_REG_STATUS, &status, 1);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "status read failed: %s",
                     esp_err_to_name(err));
            return err;
        }
        if ((status & BME280_STATUS_MEASURING) == 0) {
            done = true;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (!done) {
        ESP_LOGE(TAG, "measurement did not finish");
        return ESP_ERR_TIMEOUT;
    }

    uint8_t data[BME280_REG_DATA_LEN] = {0};
    int32_t adc_P = 0;
    int32_t adc_T = 0;
    int32_t adc_H = 0;
    /* TODO 1d (T1): read all eight data registers 0xF7..0xFE in ONE
     * burst read into data (start at BME280_REG_PRESS_MSB, length
     * sizeof(data)); if it fails, ESP_LOGE "data burst read failed:
     * %s" and return err. Then assemble the raw values (Table 18):
     *   data[0..2] press_msb, press_lsb, press_xlsb -> adc_P, 20-bit
     *   data[3..5] temp_msb,  temp_lsb,  temp_xlsb  -> adc_T, 20-bit
     *   data[6..7] hum_msb,   hum_lsb               -> adc_H, 16-bit
     * In a 20-bit value msb holds bits 19:12, lsb bits 11:4, and
     * xlsb bits 3:0 in its UPPER half (so xlsb >> 4). */
    (void)data;

    /* must run first: sets s_t_fine */
    int32_t T = compensate_T(adc_T);
    uint32_t P = compensate_P(adc_P);
    uint32_t H = compensate_H(adc_H);

    /* T1/T2 check, once: raw values and integer results (expected
     * values for the simulated registers: manual, tasks T1 and T2) */
    static bool s_logged;
    if (!s_logged) {
        s_logged = true;
        ESP_LOGI(TAG, "adc: T=%ld P=%ld H=%ld", (long)adc_T,
                 (long)adc_P, (long)adc_H);
        ESP_LOGI(TAG, "int: t_fine=%ld T=%ld P=%lu H=%lu",
                 (long)s_t_fine, (long)T, (unsigned long)P,
                 (unsigned long)H);
    }

    if (temp_c) {
        *temp_c = T / 100.0f;
    }
    if (press_hpa) {
        *press_hpa = (P / 256.0f) / 100.0f;
    }
    if (hum_pct) {
        *hum_pct = H / 1024.0f;
    }
    return ESP_OK;
}
