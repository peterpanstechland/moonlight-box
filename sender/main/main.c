#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_now.h"
#include "nvs_flash.h"
#include "esp_mac.h"
#include "driver/gpio.h"
#include "led_strip.h"

static const char *TAG = "sender";

// Config
#define LED_STRIP_GPIO      GPIO_NUM_1
#define LED_STRIP_NUM_LEDS  18 // Adjust as needed
#define HALL_SENSOR_GPIO    GPIO_NUM_2
#define HALL_DETECT_LEVEL   0 // 0 if sensor pulls low on detection

// ============================================
// P2P Mode: Receiver MAC Address
// 从 Receiver 串口日志获取 MAC 地址并填入此处
// 例如: MAC Address: 34:85:18:ab:cd:ef
// ============================================
static uint8_t receiver_mac[6] = {0xB8, 0xF8, 0x62, 0xFB, 0x83, 0x68};  // Receiver MAC

// XIAO ESP32S3 Onboard LED
// Standard XIAO ESP32S3: GPIO21 (Yellow LED, Active Low)
// Some boards may use different pins
#define ONBOARD_LED_GPIO    GPIO_NUM_21

// Alternative: Try GPIO48 if GPIO21 doesn't work (some boards have RGB LED on GPIO48)

// 逻辑: 开启 = 检测到磁铁 (Level 0) -> 磁铁靠近 -> 播放/亮灯
//       关闭 = 没有磁铁 (Level 1) -> 磁铁远离 -> 暂停/灭灯

typedef struct {
    uint8_t command; // 0: PAUSE, 1: PLAY
} moonlightbox_data_t;

enum {
    CMD_PAUSE = 0,
    CMD_PLAY = 1
};

static led_strip_handle_t led_strip;
static uint8_t current_state = 0xFF; // Invalid initial state
static volatile bool espnow_connected = false;
static volatile bool led_blink_state = false;
static volatile bool need_resync = true;  // 启动时需要同步状态

// 心跳间隔配置
#define HEARTBEAT_INTERVAL_MS   3000  // 每 3 秒发送心跳

// ESP-NOW send callback (ESP-IDF v5.5+ uses wifi_tx_info_t)
void OnDataSent(const wifi_tx_info_t *tx_info, esp_now_send_status_t status) {
    if (status == ESP_NOW_SEND_SUCCESS) {
        if (!espnow_connected) {
            ESP_LOGI(TAG, "ESP-NOW connected! Will resync state.");
            need_resync = true;  // 从断连恢复，标记需要重新同步
        }
        espnow_connected = true;
        ESP_LOGI(TAG, "ESP-NOW Send Success");
    } else {
        if (espnow_connected) {
            ESP_LOGW(TAG, "ESP-NOW connection lost!");
        }
        espnow_connected = false;
        ESP_LOGW(TAG, "ESP-NOW Send Failed");
    }
}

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

void init_led_strip() {
    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_STRIP_GPIO,
        .max_leds = LED_STRIP_NUM_LEDS,
    };
    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000, // 10MHz
    };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));
    led_strip_clear(led_strip);
}

void send_command(uint8_t cmd) {
    moonlightbox_data_t data;
    data.command = cmd;
    // P2P 单播模式：发送到指定的 Receiver MAC 地址
    esp_err_t result = esp_now_send(receiver_mac, (uint8_t *)&data, sizeof(data));
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "Sent command: %d to receiver", cmd);
    } else {
        ESP_LOGE(TAG, "Send error: %d", result);
    }
}

// Helper to run animation
void run_open_animation() {
    ESP_LOGI(TAG, "Running Open Animation");
    led_strip_clear(led_strip);
    
    int center_left = (LED_STRIP_NUM_LEDS / 2) - 1;
    int center_right = (LED_STRIP_NUM_LEDS / 2);

    for (int i = 0; i <= center_left; i++) {
        // Left side
        if (center_left - i >= 0) {
            led_strip_set_pixel(led_strip, center_left - i, 50, 50, 100); // R, G, B
        }
        // Right side
        if (center_right + i < LED_STRIP_NUM_LEDS) {
            led_strip_set_pixel(led_strip, center_right + i, 50, 50, 100); // R, G, B
        }
        led_strip_refresh(led_strip);
        vTaskDelay(pdMS_TO_TICKS(100)); // Delay for "one by one" effect
    }
}

void run_close_animation() {
    ESP_LOGI(TAG, "Running Close Animation");
    led_strip_clear(led_strip);
    led_strip_refresh(led_strip);
}

void app_main(void) {
    // Init NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Init Onboard LED
    init_onboard_led();
    
    // LED startup test - blink 3 times quickly to confirm LED is working
    for (int i = 0; i < 3; i++) {
        set_onboard_led(true);
        vTaskDelay(pdMS_TO_TICKS(100));
        set_onboard_led(false);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    
    // Init Hall Sensor GPIO
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pin_bit_mask = (1ULL << HALL_SENSOR_GPIO);
    io_conf.pull_down_en = 0;
    io_conf.pull_up_en = 1; // Pull up for active low sensor
    gpio_config(&io_conf);

    // Init LED Strip
    init_led_strip();

    // Init WiFi for ESP-NOW
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    // Init ESP-NOW
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(OnDataSent));
    
    // Register Peer (P2P 单播模式)
    esp_now_peer_info_t peerInfo = {};
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, receiver_mac, 6);  // 使用指定的 Receiver MAC
    peerInfo.channel = 0;
    peerInfo.encrypt = false;
    
    ESP_ERROR_CHECK(esp_now_add_peer(&peerInfo));
    
    ESP_LOGI(TAG, "P2P Mode - Target: %02x:%02x:%02x:%02x:%02x:%02x",
             receiver_mac[0], receiver_mac[1], receiver_mac[2],
             receiver_mac[3], receiver_mac[4], receiver_mac[5]);

    // Start LED status task
    xTaskCreate(led_status_task, "led_status", 2048, NULL, 5, NULL);

    ESP_LOGI(TAG, "Sender Initialized");
    ESP_LOGI(TAG, "Onboard LED: Blinking = Waiting, Solid = Connected");
    ESP_LOGI(TAG, "Hall Sensor GPIO: %d, Detect Level: %d", HALL_SENSOR_GPIO, HALL_DETECT_LEVEL);
    ESP_LOGI(TAG, "Heartbeat interval: %d ms", HEARTBEAT_INTERVAL_MS);

    // Counters
    int debug_counter = 0;
    int heartbeat_counter = 0;
    const int heartbeat_loops = HEARTBEAT_INTERVAL_MS / 100;  // 心跳间隔对应的循环次数

    while (1) {
        int level = gpio_get_level(HALL_SENSOR_GPIO);
        
        // 每隔 10 次循环（约 1 秒）打印一次当前 GPIO 电平
        debug_counter++;
        if (debug_counter >= 10) {
            ESP_LOGI(TAG, "DEBUG: Hall GPIO=%d, current_state=%d, connected=%d", 
                     level, current_state, espnow_connected);
            debug_counter = 0;
        }
        
        // Logic: Level == HALL_DETECT_LEVEL (0) -> Magnet -> ACTIVE/OPEN (LED ON)
        //        Level != HALL_DETECT_LEVEL (1) -> No Magnet -> INACTIVE/CLOSED (LED OFF)
        
        uint8_t new_state = (level == HALL_DETECT_LEVEL) ? 1 : 0; // 1=Active, 0=Inactive

        // ===== 状态变化检测 =====
        if (new_state != current_state) {
            ESP_LOGI(TAG, "State change detected: level=%d, new_state=%d, current_state=%d", level, new_state, current_state);
            vTaskDelay(pdMS_TO_TICKS(50)); // Debounce
            int level_check = gpio_get_level(HALL_SENSOR_GPIO);
            uint8_t state_check = (level_check == HALL_DETECT_LEVEL) ? 1 : 0;

            if (state_check == new_state) {
                current_state = new_state;
                need_resync = false;  // 状态已更新，清除重同步标记
                
                if (current_state == 1) {
                    // Active (magnet detected)
                    ESP_LOGI(TAG, "State: ACTIVE (Magnet Detected - LED ON)");
                    send_command(CMD_PLAY);
                    run_open_animation();
                } else {
                    // Inactive (no magnet)
                    ESP_LOGI(TAG, "State: INACTIVE (No Magnet - LED OFF)");
                    send_command(CMD_PAUSE);
                    run_close_animation();
                }
            }
        }
        
        // ===== 心跳机制：定期重发当前状态 =====
        heartbeat_counter++;
        if (heartbeat_counter >= heartbeat_loops) {
            heartbeat_counter = 0;
            
            if (current_state != 0xFF) {
                // 需要重同步或定期心跳
                if (need_resync) {
                    ESP_LOGI(TAG, "Resync: sending current state %d", current_state);
                    need_resync = false;
                } else {
                    ESP_LOGD(TAG, "Heartbeat: state=%d", current_state);  // Debug 级别，减少日志
                }
                send_command(current_state == 1 ? CMD_PLAY : CMD_PAUSE);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
