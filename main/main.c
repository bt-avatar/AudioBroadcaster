/**
 ******************************************************************************
 * @file        main.c
 * @version     V1.0
 * @brief       录音实验
 ******************************************************************************
 * @attention   Waiken-Smart 慧勤智远
 *
 * 实验平台:     慧勤智远 ESP32-S31 开发板
 ******************************************************************************
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "led.h"
#include "myes8389.h"
#include "myi2s.h"
#include "sdmmc.h"
#include "exfuns.h"
#include "recorder.h"
#include "wavplay.h"
#include "AURACAST/auracast_init.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>

/* 无 LCD/TP 硬件: 不创建 UI 任务 */
#define KEY0_GPIO_PIN   GPIO_NUM_61
#define KEY_DBL_CLICK_MS    300

static void key0_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << KEY0_GPIO_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
}

static void stop_playback_if_needed(uint8_t *play_active)
{
    if (*play_active) {
        wav_play_release();
        myes8389_play_stop();
        gpio_set_level(PA_CTRL_GPIO_PIN, 0);
        *play_active = 0;
        printf("[PLAY] stopped\n");
    }
}

static uint8_t find_latest_recording_path(char *out_path, size_t out_len)
{
    FF_DIR dir;
    FILINFO fi;
    uint32_t max_idx = 0;
    uint8_t found = 0;
    char best_name[32] = {0};

    if (f_opendir(&dir, "0:/RECORDER") != FR_OK) return 0;

    while (f_readdir(&dir, &fi) == FR_OK && fi.fname[0] != 0) {
        unsigned int idx = 0;
        if ((exfuns_file_type(fi.fname) & 0xF0) != 0x40) continue;
        if (sscanf(fi.fname, "REC%5u.wav", &idx) == 1) {
            if (!found || idx >= max_idx) {
                max_idx = idx;
                found = 1;
                strncpy(best_name, fi.fname, sizeof(best_name) - 1);
                best_name[sizeof(best_name) - 1] = '\0';
            }
        }
    }
    f_closedir(&dir);

    if (!found) return 0;
    snprintf(out_path, out_len, "0:/RECORDER/%s", best_name);
    return 1;
}

static void handle_single_click(uint8_t *play_active)
{
    char rec_path[64] = {0};

    if (!recorder_is_active()) {
        stop_playback_if_needed(play_active);
        recorder_toggle();
        auracast_set_stream_active(true);
        printf("[REC] start\n");
    } else {
        if (recorder_save()) {
            auracast_set_stream_active(false);
            if (recorder_get_last_path(rec_path, sizeof(rec_path))) {
                printf("[REC] stop: %s\n", rec_path);
            } else {
                printf("[REC] stop\n");
            }
        } else {
            auracast_set_stream_active(false);
            printf("[REC] stop failed\n");
        }
    }
}

static void handle_double_click(uint8_t *play_active)
{
    char path[64] = {0};

    if (recorder_is_active()) {
        printf("[PLAY] ignored while recording\n");
        return;
    }
    auracast_set_stream_active(false);
    if (!find_latest_recording_path(path, sizeof(path))) {
        printf("[PLAY] no recording file\n");
        return;
    }

    stop_playback_if_needed(play_active);
    myes8389_play_start(I2S_SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT);
    if (wav_play_start((uint8_t *)path) == 0) {
        *play_active = 1;
        printf("[PLAY] start: %s\n", path);
    } else {
        myes8389_play_stop();
        gpio_set_level(PA_CTRL_GPIO_PIN, 0);
        printf("[PLAY] start failed: %s\n", path);
    }
}

static void print_recorder_dir(void)
{
    FF_DIR dir;
    FILINFO fi;
    FRESULT fr;
    uint32_t file_count = 0;

    fr = f_opendir(&dir, "0:/RECORDER");
    if (fr != FR_OK) {
        printf("[SD] open dir failed: 0:/RECORDER (fr=%d)\n", fr);
        return;
    }

    printf("[SD] list 0:/RECORDER\n");
    while ((fr = f_readdir(&dir, &fi)) == FR_OK && fi.fname[0] != 0) {
        if ((fi.fattrib & AM_DIR) == 0) {
            printf("  %s (%lu bytes)\n", fi.fname, (unsigned long)fi.fsize);
            file_count++;
        }
    }
    f_closedir(&dir);

    if (fr != FR_OK) {
        printf("[SD] read dir failed (fr=%d)\n", fr);
    } else if (file_count == 0) {
        printf("  <empty>\n");
    }
}

/**
 * @brief       主函数
 * @param       无
 * @retval      无
 */
void app_main(void)
{
    esp_err_t ret;

    /* --- NVS --- */
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    /* --- 板级初始化 --- */
    led_init();
    // lcd_init();

    /* --- Auracast 初始化(开机即开启广播, 默认发送静音负载) --- */
    if (auracast_init() != ESP_OK) {
        printf("[AURACAST] init failed\n");
    }

    /* --- SD卡初始化 --- */
    while (sdmmc_init()) {
        // lcd_show_string(30, 110, 200, 16, 16, "SD Card Error!", RED);
        // vTaskDelay(pdMS_TO_TICKS(200));
        // lcd_fill(30, 110, 239, 126, WHITE);
        // vTaskDelay(pdMS_TO_TICKS(200));
    }

    /* --- 字体字库: Flash storage 无字库时自动从 SD 卡更新 --- */
    #if 0
    while (fonts_init()) {
        lcd_clear(WHITE);
        lcd_show_string(30, 30, 200, 16, 16, "ESP32-S31", RED);
        lcd_show_string(30, 50, 200, 16, 16, "Font Updating...", RED);

        uint8_t ok = fonts_update_font(30, 70, 16, (uint8_t *)"0:", RED);
        while (ok) {
            lcd_show_string(30, 70, 200, 16, 16, "Font Update Failed!", RED);
            vTaskDelay(pdMS_TO_TICKS(200));
            lcd_fill(20, 70, 240, 86, WHITE);
            vTaskDelay(pdMS_TO_TICKS(200));
        }
        lcd_show_string(30, 70, 200, 16, 16, "Font Update Success!   ", RED);
        vTaskDelay(pdMS_TO_TICKS(1000));
        lcd_clear(WHITE);
    }
    #endif

    /* --- I2S 初始化 --- */
    if (myi2s_init() != ESP_OK) {
        // lcd_show_string(30, 110, 200, 16, 16, "I2S Error", RED);
        printf("I2S Error\n");
        while (1) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    /* --- 触摸屏初始化(无硬件, 已禁用) --- */

    /* --- ES8389 初始化 --- */
    while (myes8389_init()) {
        // lcd_show_string(30, 110, 200, 16, 16, "ES8389 Error", RED);
        // vTaskDelay(pdMS_TO_TICKS(200));
        // lcd_fill(30, 110, 239, 126, WHITE);
        printf("ES8389 Error\n");
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    /* --- PA 使能: 录音时保持关闭, 播放时 myes8389_play_start 自动打开 --- */
    gpio_set_level(PA_CTRL_GPIO_PIN, 0);

    /* --- FatFs 初始化 --- */
    exfuns_init();

    /* --- KEY0 初始化 --- */
    key0_init();

    /* --- 录音后端初始化 --- */
    recorder_init();
    print_recorder_dir();

    /* --- KEY0 单击: 开始/停止录音; 双击: 播放最近一次录音 --- */
    printf("KEY0 control enabled. single=start/stop rec, double=play latest.\n");
    uint8_t key_prev = 1;
    uint8_t click_pending = 0;
    uint8_t play_active = 0;
    TickType_t first_click_tick = 0;
    TickType_t dbl_window = pdMS_TO_TICKS(KEY_DBL_CLICK_MS);

    while (1) {
        TickType_t now = xTaskGetTickCount();
        uint8_t key_now = gpio_get_level(KEY0_GPIO_PIN);

        if (key_prev == 1 && key_now == 0) {
            if (!click_pending) {
                click_pending = 1;
                first_click_tick = now;
            } else {
                if ((now - first_click_tick) <= dbl_window) {
                    click_pending = 0;
                    handle_double_click(&play_active);
                } else {
                    handle_single_click(&play_active);
                    first_click_tick = now;
                    click_pending = 1;
                }
            }
        }

        if (click_pending && (now - first_click_tick) > dbl_window) {
            click_pending = 0;
            handle_single_click(&play_active);
        }

        if (play_active && wav_play_is_done()) {
            stop_playback_if_needed(&play_active);
            printf("[PLAY] done\n");
        }

        key_prev = key_now;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
