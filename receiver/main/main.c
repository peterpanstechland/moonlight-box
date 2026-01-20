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
#include "driver/gpio.h"
#include "tinyusb.h"
#include "class/hid/hid_device.h"
#include "usb_descriptors.h"

static const char *TAG = "receiver";

// 固定 MAC 地址 - 所有 Receiver 使用相同的 MAC，这样任意 Transmitter 都能配对
// 这是第一个 Receiver 的 MAC 地址：b8:f8:62:fb:83:68
static uint8_t FIXED_RECEIVER_MAC[6] = {0xb8, 0xf8, 0x62, 0xfb, 0x83, 0x68};

// XIAO ESP32S3 Onboard LED
// Standard XIAO ESP32S3: GPIO21 (Yellow LED, Active Low)
// Some boards may use different pins
#define ONBOARD_LED_GPIO    GPIO_NUM_21

// Alternative: Try GPIO48 if GPIO21 doesn't work (some boards have RGB LED on GPIO48)

// ESP-NOW Data Structure
typedef struct {
    uint8_t command; // 0: STOP (盒子关闭), 1: PLAY (盒子打开)
} moonlightbox_data_t;

enum {
    CMD_STOP = 0,   // 盒子关闭 - 停止并重置
    CMD_PLAY = 1    // 盒子打开 - 从头播放
};

static volatile bool espnow_connected = false;
static volatile bool led_blink_state = false;
static uint8_t last_command = 0xFF;  // 记录上次命令，避免重复发送相同 HID

void init_onboard_led() {
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.mode = GPIO_MODE_OUTPUT;
    io_conf.pin_bit_mask = (1ULL << ONBOARD_LED_GPIO);
    io_conf.pull_down_en = 0;
    io_conf.pull_up_en = 0;
    gpio_config(&io_conf);
    gpio_set_level(ONBOARD_LED_GPIO, 1); // LED off initially (active low)
}

void set_onboard_led(bool on) {
    gpio_set_level(ONBOARD_LED_GPIO, on ? 0 : 1); // Active low
}

// LED blink task for status indication
void led_status_task(void *pvParameter) {
    while (1) {
        if (espnow_connected) {
            // Solid ON when connected
            set_onboard_led(true);
            vTaskDelay(pdMS_TO_TICKS(500));
        } else {
            // Blink when waiting for connection
            led_blink_state = !led_blink_state;
            set_onboard_led(led_blink_state);
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
}

// Callback when data is received
void OnDataRecv(const esp_now_recv_info_t *esp_now_info, const uint8_t *data, int data_len) {
    // Mark as connected when we receive any data
    espnow_connected = true;
    
    if (data_len != sizeof(moonlightbox_data_t)) {
        ESP_LOGE(TAG, "Invalid data length received: %d", data_len);
        return;
    }

    moonlightbox_data_t *msg = (moonlightbox_data_t *)data;
    ESP_LOGI(TAG, "Received command: %d", msg->command);

    if (tud_mounted()) {
        // Wake up host if suspended
        if (tud_suspended()) {
            tud_remote_wakeup();
        }

        // 检查是否与上次命令相同（心跳包），避免重复触发
        if (msg->command == last_command) {
            ESP_LOGI(TAG, "Same command as last, skipping HID (heartbeat)");
            return;
        }
        last_command = msg->command;

        if (msg->command == CMD_PLAY) {
            // 盒子打开：先 STOP 重置，再 PLAY 从头播放
            ESP_LOGI(TAG, "Box OPENED - Stop & Play from beginning");
            
            // Step 1: 发送 STOP 确保视频重置到开头
            uint16_t stop_code = 0x00B7;  // HID_USAGE_CONSUMER_STOP
            tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &stop_code, sizeof(stop_code));
            ESP_LOGI(TAG, "Sending STOP (0xB7)");
            vTaskDelay(pdMS_TO_TICKS(50));
            uint16_t release = 0;
            tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &release, sizeof(release));
            
            // Step 2: 短暂延迟让播放器处理 STOP
            vTaskDelay(pdMS_TO_TICKS(100));
            
            // Step 3: 发送 PLAY 开始播放
            uint16_t play_code = 0x00B0;  // HID_USAGE_CONSUMER_PLAY
            tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &play_code, sizeof(play_code));
            ESP_LOGI(TAG, "Sending PLAY (0xB0)");
            vTaskDelay(pdMS_TO_TICKS(50));
            tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &release, sizeof(release));
            ESP_LOGI(TAG, "Play sequence completed");
            
        } else if (msg->command == CMD_STOP) {
            // 盒子关闭：发送 STOP 停止并重置
            ESP_LOGI(TAG, "Box CLOSED - Stop and reset video");
            
            uint16_t stop_code = 0x00B7;  // HID_USAGE_CONSUMER_STOP
            tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &stop_code, sizeof(stop_code));
            ESP_LOGI(TAG, "Sending STOP (0xB7)");
            vTaskDelay(pdMS_TO_TICKS(50));
            uint16_t release = 0;
            tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &release, sizeof(release));
            ESP_LOGI(TAG, "Stop completed");
        }
    } else {
        ESP_LOGW(TAG, "USB not mounted, cannot send HID report");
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

    // Initialize Onboard LED
    init_onboard_led();
    
    // LED startup test - blink 3 times quickly to confirm LED is working
    for (int i = 0; i < 3; i++) {
        set_onboard_led(true);
        vTaskDelay(pdMS_TO_TICKS(100));
        set_onboard_led(false);
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    // 设置固定 MAC 地址（必须在 WiFi 初始化之前）
    // 这样所有 Receiver 都用同一个 MAC，任意 Transmitter 都能配对
    ESP_ERROR_CHECK(esp_base_mac_addr_set(FIXED_RECEIVER_MAC));
    ESP_LOGI(TAG, "Using fixed MAC address for universal pairing");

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

    // Start LED status task
    xTaskCreate(led_status_task, "led_status", 2048, NULL, 5, NULL);

    ESP_LOGI(TAG, "Receiver Initialized");
    ESP_LOGI(TAG, "Onboard LED: Blinking = Waiting, Solid = Connected");
    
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
