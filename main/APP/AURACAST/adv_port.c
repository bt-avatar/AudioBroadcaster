#include <stdint.h>

#include "esp_log.h"
#include "esp_err.h"

#include "adv.h"

#if CONFIG_BT_BLUEDROID_ENABLED

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "esp_bt_defs.h"
#include "esp_gap_ble_api.h"

static const char *TAG = AURACAST_TAG;

static SemaphoreHandle_t s_adv_sem;
static esp_bt_status_t s_adv_op_status;

#define WAIT_API(_call) EXAMPLE_WAIT_API_CHECK(_call, s_adv_sem, portMAX_DELAY, s_adv_op_status)

static esp_ble_gap_ext_adv_params_t s_ext_adv_params = {
    .type = ESP_BLE_GAP_SET_EXT_ADV_PROP_NONCONN_NONSCANNABLE_UNDIRECTED,
    .interval_min = ESP_BLE_GAP_ADV_ITVL_MS(ADV_INTERVAL_MS),
    .interval_max = ESP_BLE_GAP_ADV_ITVL_MS(ADV_INTERVAL_MS),
    .channel_map = ADV_CHNL_ALL,
    .filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
    .primary_phy = ESP_BLE_GAP_PHY_1M,
    .max_skip = 0,
    .secondary_phy = ESP_BLE_GAP_PHY_2M,
    .sid = ADV_SID,
    .scan_req_notif = false,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .tx_power = ADV_TX_POWER,
};

static esp_ble_gap_periodic_adv_params_t s_periodic_adv_params = {
    .interval_min = ESP_BLE_GAP_PERIODIC_ADV_ITVL_MS(PER_ADV_INTERVAL_MS),
    .interval_max = ESP_BLE_GAP_PERIODIC_ADV_ITVL_MS(PER_ADV_INTERVAL_MS),
    .properties = 0,
};

static esp_ble_gap_ext_adv_t s_ext_adv_inst[1] = {
    [0] = { ADV_HANDLE, 0, 0 },
};

static void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_GAP_BLE_EXT_ADV_SET_PARAMS_COMPLETE_EVT:
        s_adv_op_status = param->ext_adv_set_params.status;
        xSemaphoreGive(s_adv_sem);
        break;
    case ESP_GAP_BLE_EXT_ADV_DATA_SET_COMPLETE_EVT:
        s_adv_op_status = param->ext_adv_data_set.status;
        xSemaphoreGive(s_adv_sem);
        break;
    case ESP_GAP_BLE_EXT_ADV_START_COMPLETE_EVT:
        s_adv_op_status = param->ext_adv_start.status;
        xSemaphoreGive(s_adv_sem);
        break;
    case ESP_GAP_BLE_PERIODIC_ADV_SET_PARAMS_COMPLETE_EVT:
        s_adv_op_status = param->peroid_adv_set_params.status;
        xSemaphoreGive(s_adv_sem);
        break;
    case ESP_GAP_BLE_PERIODIC_ADV_DATA_SET_COMPLETE_EVT:
        s_adv_op_status = param->period_adv_data_set.status;
        xSemaphoreGive(s_adv_sem);
        break;
    case ESP_GAP_BLE_PERIODIC_ADV_START_COMPLETE_EVT:
        s_adv_op_status = param->period_adv_start.status;
        xSemaphoreGive(s_adv_sem);
        break;
    default:
        break;
    }
}

int app_host_init(void)
{
    esp_err_t err;

    s_adv_sem = xSemaphoreCreateBinary();
    if (s_adv_sem == NULL) {
        ESP_LOGE(AURACAST_TAG, "Failed to create adv semaphore");
        return -1;
    }

    err = esp_ble_gap_register_callback(gap_event_handler);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "Failed to register GAP callback, err %d", err);
        vSemaphoreDelete(s_adv_sem);
        return err;
    }

    return 0;
}

int ext_adv_start(const uint8_t *ext_data, uint8_t ext_len, const uint8_t *per_data, uint8_t per_len)
{
    WAIT_API(esp_ble_gap_ext_adv_set_params(ADV_HANDLE, &s_ext_adv_params));
    WAIT_API(esp_ble_gap_config_ext_adv_data_raw(ADV_HANDLE, ext_len, ext_data));
    WAIT_API(esp_ble_gap_periodic_adv_set_params(ADV_HANDLE, &s_periodic_adv_params));
#if CONFIG_BT_BLE_FEAT_PERIODIC_ADV_ENH
    WAIT_API(esp_ble_gap_config_periodic_adv_data_raw(ADV_HANDLE, per_len, per_data, false));
    WAIT_API(esp_ble_gap_periodic_adv_start(ADV_HANDLE, true));
#else
    WAIT_API(esp_ble_gap_config_periodic_adv_data_raw(ADV_HANDLE, per_len, per_data));
    WAIT_API(esp_ble_gap_periodic_adv_start(ADV_HANDLE));
#endif
    WAIT_API(esp_ble_gap_ext_adv_start(1, s_ext_adv_inst));

    ESP_LOGI(AURACAST_TAG, "Advertising started (handle %u)", ADV_HANDLE);
    return 0;
}

#else

#include "host/ble_gap.h"

static int gap_event_cb(struct ble_gap_event *event, void *arg)
{
    return 0;
}

int app_host_init(void)
{
    return 0;
}

int ext_adv_start(const uint8_t *ext_data, uint8_t ext_len, const uint8_t *per_data, uint8_t per_len)
{
    struct ble_gap_periodic_adv_params per_params = {0};
    struct ble_gap_ext_adv_params ext_params = {0};
    struct os_mbuf *data;
    int err;

    ext_params.connectable = 0;
    ext_params.scannable = 0;
    ext_params.legacy_pdu = 0;
    ext_params.own_addr_type = BLE_OWN_ADDR_PUBLIC;
    ext_params.primary_phy = BLE_HCI_LE_PHY_1M;
    ext_params.secondary_phy = BLE_HCI_LE_PHY_2M;
    ext_params.tx_power = ADV_TX_POWER;
    ext_params.sid = ADV_SID;
    ext_params.itvl_min = BLE_GAP_ADV_ITVL_MS(ADV_INTERVAL_MS);
    ext_params.itvl_max = BLE_GAP_ADV_ITVL_MS(ADV_INTERVAL_MS);

    err = ble_gap_ext_adv_configure(ADV_HANDLE, &ext_params, NULL, gap_event_cb, NULL);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "Failed to configure ext adv params, err %d", err);
        return err;
    }

    data = os_msys_get_pkthdr(ext_len, 0);
    if (data == NULL) {
        ESP_LOGE(AURACAST_TAG, "Failed to get ext adv mbuf");
        return -1;
    }

    err = os_mbuf_append(data, ext_data, ext_len);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "Failed to append ext adv data, err %d", err);
        os_mbuf_free_chain(data);
        return err;
    }

    err = ble_gap_ext_adv_set_data(ADV_HANDLE, data);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "Failed to set ext adv data, err %d", err);
        return err;
    }

    per_params.include_tx_power = 0;
    per_params.itvl_min = BLE_GAP_PERIODIC_ITVL_MS(PER_ADV_INTERVAL_MS);
    per_params.itvl_max = BLE_GAP_PERIODIC_ITVL_MS(PER_ADV_INTERVAL_MS);

    err = ble_gap_periodic_adv_configure(ADV_HANDLE, &per_params);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "Failed to configure per adv params, err %d", err);
        return err;
    }

    data = os_msys_get_pkthdr(per_len, 0);
    if (data == NULL) {
        ESP_LOGE(AURACAST_TAG, "Failed to get per adv mbuf");
        return -1;
    }

    err = os_mbuf_append(data, per_data, per_len);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "Failed to append per adv data, err %d", err);
        os_mbuf_free_chain(data);
        return err;
    }

    err = ble_gap_periodic_adv_set_data(ADV_HANDLE, data);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "Failed to set per adv data, err %d", err);
        return err;
    }

    err = ble_gap_periodic_adv_start(ADV_HANDLE);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "Failed to start per advertising, err %d", err);
        return err;
    }

    err = ble_gap_ext_adv_start(ADV_HANDLE, 0, 0);
    if (err) {
        ESP_LOGE(AURACAST_TAG, "Failed to start ext advertising, err %d", err);
        return err;
    }

    ESP_LOGI(AURACAST_TAG, "Advertising started (handle %u)", ADV_HANDLE);
    return 0;
}

#endif

