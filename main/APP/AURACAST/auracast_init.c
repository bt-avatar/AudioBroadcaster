#include "auracast_init.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/ringbuf.h"

#include "esp_ble_audio_lc3_defs.h"
#include "esp_ble_audio_bap_api.h"
#include "esp_ble_audio_pacs_api.h"
#include "esp_ble_audio_bap_lc3_preset_defs.h"

#include "esp_audio_enc.h"
#include "esp_lc3_enc.h"

#include "ble_audio_example_init.h"
#include "ble_audio_example_utils.h"

#include "adv.h"

ESP_BLE_AUDIO_BAP_LC3_BROADCAST_PRESET_16_2_1_DEFINE(preset_active,
                                                     ESP_BLE_AUDIO_LOCATION_FRONT_LEFT,
                                                     ESP_BLE_AUDIO_CONTEXT_TYPE_UNSPECIFIED);

#define LOCAL_DEVICE_NAME      "S31_Auracast_Talk"
#define LOCAL_DEVICE_NAME_LEN  (sizeof(LOCAL_DEVICE_NAME) - 1)

#define LOCAL_BROADCAST_CODE   ""
#define LOCAL_BROADCAST_ID     0x123456

#define STREAM_COUNT            CONFIG_BT_BAP_BROADCAST_SRC_STREAM_COUNT
#define SUBGROUP_COUNT          CONFIG_BT_BAP_BROADCAST_SRC_SUBGROUP_COUNT
#define AURACAST_LC3_QUEUE_DEPTH      24
#define AURACAST_LC3_FRAME_MAX_BYTES  200

static struct auracast_stream_ctx {
    esp_ble_audio_bap_stream_t stream;
    uint16_t seq_num;
    uint8_t *data;
    example_audio_tx_scheduler_t scheduler;
} s_streams[STREAM_COUNT];

static esp_ble_audio_bap_broadcast_source_t *s_broadcast_source;
static bool s_ready;
static bool s_stream_active;
static SemaphoreHandle_t s_lc3_mutex;
static RingbufHandle_t s_lc3_rb;
static esp_audio_enc_handle_t s_lc3_enc;
static int s_lc3_in_size;
static int s_lc3_out_size;
static int s_lc3_sdu;
static int s_lc3_in_fill;
static uint8_t *s_lc3_in_buf;
static uint8_t *s_lc3_out_buf;

static void lc3_ringbuf_flush(void)
{
    size_t item_size = 0;
    uint8_t *item = NULL;

    if (s_lc3_rb == NULL) {
        return;
    }

    while ((item = (uint8_t *)xRingbufferReceive(s_lc3_rb, &item_size, 0)) != NULL) {
        vRingbufferReturnItem(s_lc3_rb, item);
    }
}

static esp_err_t lc3_encoder_init(void)
{
    esp_lc3_enc_config_t lc3_cfg = ESP_LC3_ENC_CONFIG_DEFAULT();
    esp_audio_enc_config_t enc_cfg = {0};
    esp_audio_err_t aerr;

    s_lc3_mutex = xSemaphoreCreateMutex();
    if (s_lc3_mutex == NULL) {
        ESP_LOGE(AURACAST_TAG, "create lc3 mutex failed");
        return ESP_ERR_NO_MEM;
    }

    aerr = esp_lc3_enc_register();
    if (aerr != ESP_AUDIO_ERR_OK && aerr != ESP_AUDIO_ERR_ALREADY_EXIST) {
        ESP_LOGE(AURACAST_TAG, "esp_lc3_enc_register failed: %d", aerr);
        return ESP_FAIL;
    }

    lc3_cfg.sample_rate = 16000;
    lc3_cfg.bits_per_sample = 16;
    lc3_cfg.channel = 1;
    lc3_cfg.frame_dms = 100;
    lc3_cfg.nbyte = 40;
    lc3_cfg.len_prefixed = false;

    enc_cfg.type = ESP_AUDIO_TYPE_LC3;
    enc_cfg.cfg = &lc3_cfg;
    enc_cfg.cfg_sz = sizeof(lc3_cfg);

    aerr = esp_audio_enc_open(&enc_cfg, &s_lc3_enc);
    if (aerr != ESP_AUDIO_ERR_OK || s_lc3_enc == NULL) {
        ESP_LOGE(AURACAST_TAG, "esp_audio_enc_open(LC3) failed: %d", aerr);
        return ESP_FAIL;
    }

    aerr = esp_audio_enc_get_frame_size(s_lc3_enc, &s_lc3_in_size, &s_lc3_out_size);
    if (aerr != ESP_AUDIO_ERR_OK || s_lc3_in_size <= 0 || s_lc3_out_size <= 0) {
        ESP_LOGE(AURACAST_TAG, "esp_audio_enc_get_frame_size failed: %d", aerr);
        return ESP_FAIL;
    }

    s_lc3_in_buf = calloc(1, (size_t)s_lc3_in_size);
    s_lc3_out_buf = calloc(1, (size_t)s_lc3_out_size);
    if (s_lc3_in_buf == NULL || s_lc3_out_buf == NULL) {
        ESP_LOGE(AURACAST_TAG, "alloc lc3 buffers failed");
        return ESP_ERR_NO_MEM;
    }

    if (s_lc3_out_size > AURACAST_LC3_FRAME_MAX_BYTES) {
        ESP_LOGE(AURACAST_TAG, "lc3 out frame too large: %d", s_lc3_out_size);
        return ESP_FAIL;
    }

    s_lc3_sdu = 40;
    s_lc3_rb = xRingbufferCreate((size_t)(AURACAST_LC3_QUEUE_DEPTH * AURACAST_LC3_FRAME_MAX_BYTES),
                                 RINGBUF_TYPE_NOSPLIT);
    if (s_lc3_rb == NULL) {
        ESP_LOGE(AURACAST_TAG, "create lc3 ringbuf failed");
        return ESP_ERR_NO_MEM;
    }
    s_lc3_in_fill = 0;
    ESP_LOGI(AURACAST_TAG, "LC3 encoder ready: in=%d out=%d", s_lc3_in_size, s_lc3_out_size);
    return ESP_OK;
}

static void broadcast_source_tx(struct auracast_stream_ctx *stream_ctx);

static int stream_index(const esp_ble_audio_bap_stream_t *stream)
{
    for (size_t i = 0; i < ARRAY_SIZE(s_streams); i++) {
        if (&s_streams[i].stream == stream) {
            return (int)i;
        }
    }
    return -1;
}

static void stream_started_cb(esp_ble_audio_bap_stream_t *stream)
{
    struct auracast_stream_ctx *stream_ctx = CONTAINER_OF(stream, struct auracast_stream_ctx, stream);
    int idx = stream_index(stream);
    esp_err_t err;

    ESP_LOGI(AURACAST_TAG, "[BIS #%d] Stream started", idx);

    if (stream_ctx->stream.qos == NULL || stream_ctx->stream.qos->sdu == 0) {
        ESP_LOGE(AURACAST_TAG, "[BIS #%d] Invalid QoS", idx);
        return;
    }

    if (stream_ctx->data == NULL) {
        stream_ctx->data = calloc(1, stream_ctx->stream.qos->sdu);
        if (stream_ctx->data == NULL) {
            ESP_LOGE(AURACAST_TAG, "[BIS #%d] alloc fail (sdu %u)", idx, stream_ctx->stream.qos->sdu);
            return;
        }

        if (s_lc3_mutex != NULL) {
            s_lc3_sdu = (int)stream_ctx->stream.qos->sdu;
        }
    }

    stream_ctx->seq_num = 0;
    example_audio_tx_scheduler_reset(&stream_ctx->scheduler);
    err = example_audio_tx_scheduler_start(&stream_ctx->scheduler, preset_active.qos.interval);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "[BIS #%d] scheduler start fail, err %d", idx, err);
        return;
    }

    broadcast_source_tx(stream_ctx);
}

static void stream_stopped_cb(esp_ble_audio_bap_stream_t *stream, uint8_t reason)
{
    struct auracast_stream_ctx *stream_ctx = CONTAINER_OF(stream, struct auracast_stream_ctx, stream);
    int idx = stream_index(stream);
    esp_err_t err;

    ESP_LOGI(AURACAST_TAG, "[BIS #%d] Stream stopped, reason 0x%02x", idx, reason);
    err = example_audio_tx_scheduler_stop(&stream_ctx->scheduler);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "[BIS #%d] scheduler stop fail, err %d", idx, err);
    }
}

static void stream_disconnected_cb(esp_ble_audio_bap_stream_t *stream, uint8_t reason)
{
    struct auracast_stream_ctx *stream_ctx = CONTAINER_OF(stream, struct auracast_stream_ctx, stream);
    int idx = stream_index(stream);
    esp_err_t err;

    ESP_LOGI(AURACAST_TAG, "[BIS #%d] ISO disconnected, reason 0x%02x", idx, reason);
    err = example_audio_tx_scheduler_stop(&stream_ctx->scheduler);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "[BIS #%d] scheduler stop fail, err %d", idx, err);
    }
}

static void stream_sent_cb(esp_ble_audio_bap_stream_t *stream, void *user_data)
{
    struct auracast_stream_ctx *stream_ctx = CONTAINER_OF(stream, struct auracast_stream_ctx, stream);
    char name[24];

    snprintf(name, sizeof(name), "BIS #%d", stream_index(stream));
    example_audio_tx_scheduler_on_sent(&stream_ctx->scheduler, user_data, AURACAST_TAG, name);
}

static esp_ble_audio_bap_stream_ops_t s_stream_ops = {
    .started      = stream_started_cb,
    .stopped      = stream_stopped_cb,
    .sent         = stream_sent_cb,
    .disconnected = stream_disconnected_cb,
};

static bool stream_is_streaming(const esp_ble_audio_bap_stream_t *stream)
{
    esp_ble_audio_bap_ep_info_t ep_info = {0};

    if (stream->ep == NULL) {
        return false;
    }
    if (esp_ble_audio_bap_ep_get_info(stream->ep, &ep_info)) {
        return false;
    }
    return (ep_info.state == ESP_BLE_AUDIO_BAP_EP_STATE_STREAMING);
}

static void broadcast_source_tx(struct auracast_stream_ctx *stream_ctx)
{
    esp_err_t err;
    int idx;

    if (!stream_is_streaming(&stream_ctx->stream)) {
        return;
    }
    if (stream_ctx->stream.qos == NULL || stream_ctx->stream.qos->sdu == 0 || stream_ctx->data == NULL) {
        return;
    }

    idx = stream_index(&stream_ctx->stream);
    if (!s_stream_active) {
        memset(stream_ctx->data, 0, stream_ctx->stream.qos->sdu);
    } else {
        size_t got = 0;
        if (s_lc3_rb != NULL) {
            size_t item_size = 0;
            uint8_t *item = (uint8_t *)xRingbufferReceive(s_lc3_rb, &item_size, 0);
            if (item != NULL) {
                got = item_size;
                if (got > stream_ctx->stream.qos->sdu) {
                    got = stream_ctx->stream.qos->sdu;
                }
                memcpy(stream_ctx->data, item, got);
                vRingbufferReturnItem(s_lc3_rb, item);
            }
        }
        if (got < stream_ctx->stream.qos->sdu) {
            memset(stream_ctx->data + got, 0, stream_ctx->stream.qos->sdu - got);
        }
    }

    err = esp_ble_audio_bap_stream_send(&stream_ctx->stream,
                                        stream_ctx->data,
                                        stream_ctx->stream.qos->sdu,
                                        stream_ctx->seq_num);
    if (!err) {
        stream_ctx->seq_num++;
    } else {
        ESP_LOGD(AURACAST_TAG, "[BIS #%d] send fail, err %d", idx, err);
    }
}

static void tx_scheduler_cb(void *arg)
{
    struct auracast_stream_ctx *stream_ctx = arg;
    if (stream_ctx == NULL) {
        return;
    }
    broadcast_source_tx(stream_ctx);
}

static void source_started_cb(esp_ble_audio_bap_broadcast_source_t *source)
{
    ESP_LOGI(AURACAST_TAG, "Broadcast source started");
}

static void source_stopped_cb(esp_ble_audio_bap_broadcast_source_t *source, uint8_t reason)
{
    ESP_LOGI(AURACAST_TAG, "Broadcast source stopped, reason 0x%02x", reason);

    for (size_t i = 0; i < ARRAY_SIZE(s_streams); i++) {
        if (s_streams[i].data != NULL) {
            free(s_streams[i].data);
            s_streams[i].data = NULL;
        }
    }
}

static esp_err_t broadcast_source_setup(void)
{
    esp_ble_audio_bap_broadcast_source_subgroup_param_t subgroup_param[SUBGROUP_COUNT];
    esp_ble_audio_bap_broadcast_source_stream_param_t stream_params[STREAM_COUNT];
    esp_ble_audio_bap_broadcast_source_param_t create_param = {0};
    size_t streams_per_subgroup;
    uint8_t single_chan[] = {
        ESP_BLE_AUDIO_CODEC_DATA(ESP_BLE_AUDIO_CODEC_CFG_CHAN_ALLOC,
                                 EXAMPLE_BYTES_LIST_LE32(ESP_BLE_AUDIO_LOCATION_FRONT_LEFT))
    };
    static esp_ble_audio_bap_broadcast_source_cb_t source_cb = {
        .started = source_started_cb,
        .stopped = source_stopped_cb,
    };
    esp_err_t err;

    err = esp_ble_audio_bap_broadcast_source_register_cb(&source_cb);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "register source cb fail, err %d", err);
        return err;
    }

    streams_per_subgroup = ARRAY_SIZE(stream_params) / ARRAY_SIZE(subgroup_param);
    for (size_t i = 0; i < ARRAY_SIZE(subgroup_param); i++) {
        subgroup_param[i].params_count = streams_per_subgroup;
        subgroup_param[i].params = stream_params + i * streams_per_subgroup;
        subgroup_param[i].codec_cfg = &preset_active.codec_cfg;
    }

    for (size_t i = 0; i < ARRAY_SIZE(stream_params); i++) {
        stream_params[i].stream = &s_streams[i].stream;
        stream_params[i].data = single_chan;
        stream_params[i].data_len = sizeof(single_chan);
        esp_ble_audio_bap_stream_cb_register(stream_params[i].stream, &s_stream_ops);
    }

    create_param.params_count = ARRAY_SIZE(subgroup_param);
    create_param.params = subgroup_param;
    create_param.qos = &preset_active.qos;
    create_param.encryption = (strlen(LOCAL_BROADCAST_CODE) > 0);
    create_param.packing = ESP_BLE_ISO_PACKING_SEQUENTIAL;
    if (create_param.encryption) {
        memcpy(create_param.broadcast_code, LOCAL_BROADCAST_CODE, strlen(LOCAL_BROADCAST_CODE));
    }

    err = esp_ble_audio_bap_broadcast_source_create(&create_param, &s_broadcast_source);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "create source fail, err %d", err);
        return err;
    }
    return ESP_OK;
}

static uint8_t *ext_adv_data_get(uint8_t *data_len)
{
    uint8_t *data;
    uint32_t broadcast_id = LOCAL_BROADCAST_ID;

    *data_len = 7 + 2 + LOCAL_DEVICE_NAME_LEN;
    data = calloc(1, *data_len);
    if (data == NULL) {
        return NULL;
    }

    data[0] = 0x06;
    data[1] = EXAMPLE_AD_TYPE_SERVICE_DATA16;
    data[2] = (ESP_BLE_AUDIO_UUID_BROADCAST_AUDIO_VAL & 0xFF);
    data[3] = ((ESP_BLE_AUDIO_UUID_BROADCAST_AUDIO_VAL >> 8) & 0xFF);
    data[4] = (broadcast_id & 0xFF);
    data[5] = ((broadcast_id >> 8) & 0xFF);
    data[6] = ((broadcast_id >> 16) & 0xFF);
    data[7] = LOCAL_DEVICE_NAME_LEN + 1;
    data[8] = EXAMPLE_AD_TYPE_NAME_COMPLETE;
    memcpy(data + 9, LOCAL_DEVICE_NAME, LOCAL_DEVICE_NAME_LEN);

    return data;
}

static uint8_t *per_adv_data_get(uint8_t *data_len)
{
    NET_BUF_SIMPLE_DEFINE(base_buf, 128);
    uint8_t *data;
    esp_err_t err;

    err = esp_ble_audio_bap_broadcast_source_get_base(s_broadcast_source, &base_buf);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "get BASE fail, err %d", err);
        return NULL;
    }

    *data_len = 2 + base_buf.len;
    data = calloc(1, *data_len);
    if (data == NULL) {
        return NULL;
    }

    data[0] = 1 + base_buf.len;
    data[1] = EXAMPLE_AD_TYPE_SERVICE_DATA16;
    memcpy(data + 2, base_buf.data, base_buf.len);
    return data;
}

static esp_err_t broadcast_start(void)
{
    esp_ble_audio_bap_broadcast_adv_info_t info = {
        .adv_handle = ADV_HANDLE,
    };
    uint8_t *ext_data = NULL;
    uint8_t *per_data = NULL;
    uint8_t ext_len = 0;
    uint8_t per_len = 0;
    esp_err_t err = ESP_OK;

    ext_data = ext_adv_data_get(&ext_len);
    if (ext_data == NULL) {
        err = ESP_ERR_NO_MEM;
        goto end;
    }
    per_data = per_adv_data_get(&per_len);
    if (per_data == NULL) {
        err = ESP_ERR_NO_MEM;
        goto end;
    }
    if (ext_adv_start(ext_data, ext_len, per_data, per_len)) {
        err = ESP_FAIL;
        goto end;
    }
    err = esp_ble_audio_bap_broadcast_adv_add(&info);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "broadcast adv add fail, err %d", err);
        goto end;
    }
    err = esp_ble_audio_bap_broadcast_source_start(s_broadcast_source, ADV_HANDLE);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "source start fail, err %d", err);
    }

end:
    if (ext_data != NULL) {
        free(ext_data);
    }
    if (per_data != NULL) {
        free(per_data);
    }
    return err;
}

esp_err_t auracast_init(void)
{
    esp_err_t err;

    if (s_ready) {
        return ESP_OK;
    }

    err = bluetooth_init();
    if (err) {
        ESP_LOGE(AURACAST_TAG, "bluetooth init fail, err %d", err);
        return err;
    }
    if (app_host_init()) {
        ESP_LOGE(AURACAST_TAG, "host init fail");
        return ESP_FAIL;
    }
    err = esp_ble_audio_common_init(NULL);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "audio common init fail, err %d", err);
        return err;
    }
    err = broadcast_source_setup();
    if (err) {
        return err;
    }
    err = esp_ble_audio_common_start(NULL);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "audio common start fail, err %d", err);
        return err;
    }
    for (size_t i = 0; i < ARRAY_SIZE(s_streams); i++) {
        err = example_audio_tx_scheduler_init(&s_streams[i].scheduler, tx_scheduler_cb, &s_streams[i]);
        if (err) {
            ESP_LOGE(AURACAST_TAG, "scheduler init fail[%zu], err %d", i, err);
            return err;
        }
    }
    err = lc3_encoder_init();
    if (err) {
        return err;
    }

    err = broadcast_start();
    if (err) {
        return err;
    }

    s_stream_active = false;
    s_ready = true;
    ESP_LOGI(AURACAST_TAG, "Auracast init done, BIS preset=16_2_1, LC3 channel=1");
    return ESP_OK;
}

void auracast_set_stream_active(bool active)
{
    s_stream_active = active;
    if (!active) {
        if (s_lc3_mutex != NULL && xSemaphoreTake(s_lc3_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            s_lc3_in_fill = 0;
            xSemaphoreGive(s_lc3_mutex);
        }
        lc3_ringbuf_flush();
    }
}

bool auracast_is_ready(void)
{
    return s_ready;
}

void auracast_push_pcm_stereo16(const uint8_t *pcm, size_t bytes)
{
    esp_audio_enc_in_frame_t in_frame = {0};
    esp_audio_enc_out_frame_t out_frame = {0};
    size_t i = 0;
    esp_audio_err_t aerr;

    if (!s_ready || !s_stream_active || s_lc3_enc == NULL || s_lc3_mutex == NULL) {
        return;
    }
    if (pcm == NULL || bytes < 4) {
        return;
    }
    if (xSemaphoreTake(s_lc3_mutex, pdMS_TO_TICKS(20)) != pdTRUE) {
        return;
    }

    while ((i + 3U) < bytes) {
        int16_t l = (int16_t)((uint16_t)pcm[i] | ((uint16_t)pcm[i + 1U] << 8));
        int16_t r = (int16_t)((uint16_t)pcm[i + 2U] | ((uint16_t)pcm[i + 3U] << 8));
        int16_t m = (int16_t)(((int32_t)l + (int32_t)r) / 2);

        s_lc3_in_buf[s_lc3_in_fill++] = (uint8_t)(m & 0xFF);
        s_lc3_in_buf[s_lc3_in_fill++] = (uint8_t)((m >> 8) & 0xFF);
        i += 4U;

        if (s_lc3_in_fill >= s_lc3_in_size) {
            in_frame.buffer = s_lc3_in_buf;
            in_frame.len = (uint32_t)s_lc3_in_size;
            out_frame.buffer = s_lc3_out_buf;
            out_frame.len = (uint32_t)s_lc3_out_size;
            out_frame.encoded_bytes = 0;

            aerr = esp_audio_enc_process(s_lc3_enc, &in_frame, &out_frame);
            if (aerr == ESP_AUDIO_ERR_OK && out_frame.encoded_bytes > 0) {
                uint8_t send_buf[AURACAST_LC3_FRAME_MAX_BYTES] = {0};
                size_t send_len = out_frame.encoded_bytes;

                if (send_len > AURACAST_LC3_FRAME_MAX_BYTES) {
                    send_len = AURACAST_LC3_FRAME_MAX_BYTES;
                }

                if (s_lc3_sdu > 0 && out_frame.encoded_bytes != (uint32_t)s_lc3_sdu) {
                    if (out_frame.encoded_bytes > (uint32_t)s_lc3_sdu) {
                        send_len = (size_t)s_lc3_sdu;
                        memcpy(send_buf, s_lc3_out_buf, send_len);
                    } else {
                        send_len = (size_t)s_lc3_sdu;
                        memcpy(send_buf, s_lc3_out_buf, out_frame.encoded_bytes);
                    }
                } else {
                    memcpy(send_buf, s_lc3_out_buf, send_len);
                }

                if (s_lc3_rb != NULL) {
                    BaseType_t ok = xRingbufferSend(s_lc3_rb, send_buf, send_len, 0);
                    if (ok != pdTRUE) {
                        size_t old_len = 0;
                        uint8_t *old = (uint8_t *)xRingbufferReceive(s_lc3_rb, &old_len, 0);
                        if (old != NULL) {
                            vRingbufferReturnItem(s_lc3_rb, old);
                            (void)xRingbufferSend(s_lc3_rb, send_buf, send_len, 0);
                        }
                    }
                }
            }
            s_lc3_in_fill = 0;
        }
    }

    xSemaphoreGive(s_lc3_mutex);
}

