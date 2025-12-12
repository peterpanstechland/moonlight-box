#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_now.h"
#include "nvs_flash.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "tinyusb.h"
#include "class/hid/hid_device.h"
#include "usb_descriptors.h"

static const char *TAG = "receiver";

// ESP-NOW Data Structure
typedef struct {
    uint8_t command; // 0: PAUSE, 1: PLAY
} moonlightbox_data_t;

enum {
    CMD_PAUSE = 0,
    CMD_PLAY = 1
};

// Callback when data is received
void OnDataRecv(const esp_now_recv_info_t *esp_now_info, const uint8_t *data, int data_len) {
    if (data_len != sizeof(moonlightbox_data_t)) {
        ESP_LOGE(TAG, "Invalid data length received");
        return;
    }

    moonlightbox_data_t *msg = (moonlightbox_data_t *)data;
    ESP_LOGI(TAG, "Received command: %d", msg->command);

    if (tud_mounted()) {
        // Wake up host if suspended
        if (tud_suspended()) {
            tud_remote_wakeup();
        }

        uint16_t key_code = 0;
        if (msg->command == CMD_PLAY) {
            key_code = HID_USAGE_CONSUMER_PLAY_PAUSE; 
            ESP_LOGI(TAG, "Sending PLAY_PAUSE");
        } else if (msg->command == CMD_PAUSE) {
            key_code = HID_USAGE_CONSUMER_PLAY_PAUSE;
            ESP_LOGI(TAG, "Sending PLAY_PAUSE (for pause)");
        }

        if (key_code != 0) {
            // Send HID consumer control report (key press)
            tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &key_code, sizeof(key_code));
            // Short delay to register key press
            vTaskDelay(pdMS_TO_TICKS(50));
            // Release key
            uint16_t release = 0;
            tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &release, sizeof(release));
        }
    }
}

// TinyUSB Callbacks
void tud_mount_cb(void) {
    ESP_LOGI(TAG, "USB Mounted");
}

void tud_umount_cb(void) {
    ESP_LOGI(TAG, "USB Unmounted");
}

void tud_suspend_cb(bool remote_wakeup_en) {
    (void) remote_wakeup_en;
    ESP_LOGI(TAG, "USB Suspended");
}

void tud_resume_cb(void) {
    ESP_LOGI(TAG, "USB Resumed");
}

// Invoked when received GET_REPORT control request
uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t* buffer, uint16_t reqlen) {
    (void) instance;
    (void) report_id;
    (void) report_type;
    (void) buffer;
    (void) reqlen;
    return 0;
}

// Invoked when received SET_REPORT control request
void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t const* buffer, uint16_t bufsize) {
    (void) instance;
    (void) report_id;
    (void) report_type;
    (void) buffer;
    (void) bufsize;
}

void app_main(void) {
    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Initialize WiFi
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    // Initialize ESP-NOW
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(OnDataRecv));

    ESP_LOGI(TAG, "Receiver Initialized");
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "MAC Address: %02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    // Initialize TinyUSB with custom HID descriptor
    const tinyusb_config_t tusb_cfg = {
        .device_descriptor = &desc_device,
        .string_descriptor = string_desc_arr,
        .string_descriptor_count = STRING_DESC_ARR_SIZE,
        .external_phy = false,
        .configuration_descriptor = desc_configuration,
    };
    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));

    ESP_LOGI(TAG, "USB HID Initialized");

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
