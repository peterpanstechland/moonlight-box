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
#define LED_STRIP_NUM_LEDS  8 // Adjust as needed
#define HALL_SENSOR_GPIO    GPIO_NUM_2
#define HALL_DETECT_LEVEL   0 // 0 if sensor pulls low on detection

// Logic: Open = Magnet Detected (Level 0)
//        Closed = No Magnet (Level 1)

typedef struct {
    uint8_t command; // 0: PAUSE, 1: PLAY
} moonlightbox_data_t;

enum {
    CMD_PAUSE = 0,
    CMD_PLAY = 1
};

static led_strip_handle_t led_strip;
static uint8_t current_state = 0xFF; // Invalid initial state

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
    uint8_t broadcast_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    esp_err_t result = esp_now_send(broadcast_mac, (uint8_t *)&data, sizeof(data));
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "Sent command: %d", cmd);
    } else {
        ESP_LOGE(TAG, "Send error: %d", result);
    }
}

void led_animation_task(void *pvParameter) {
    bool is_open = false;
    while (1) {
        // Check global state (or receive notification)
        // For simplicity, we check the static variable or receive signal
        // Here we just handle the animation logic based on state
        
        // Actually, we can run the animation logic directly in the main loop or here.
        // Let's control LEDs from the main loop state change for simplicity, 
        // or use this task for dynamic effects.
        
        // If we want "lighting up one by one", it's a blocking sequence or stateful.
        // Let's do it in the main loop on state change for now to avoid complexity,
        // unless we want non-blocking.
        
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// Helper to run animation
void run_open_animation() {
    ESP_LOGI(TAG, "Running Open Animation");
    led_strip_clear(led_strip);
    for (int i = 0; i < LED_STRIP_NUM_LEDS; i++) {
        // Set color (e.g., Warm White or Blue)
        led_strip_set_pixel(led_strip, i, 50, 50, 100); // R, G, B
        led_strip_refresh(led_strip);
        vTaskDelay(pdMS_TO_TICKS(100)); // Delay for "one by one" effect
    }
}

void run_close_animation() {
    ESP_LOGI(TAG, "Running Close Animation");
    led_strip_clear(led_strip);
}

void app_main(void) {
    // Init NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Init GPIO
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
    
    // Register Peer (Broadcast)
    esp_now_peer_info_t peerInfo = {};
    memset(&peerInfo, 0, sizeof(peerInfo));
    for (int i = 0; i < 6; ++i) peerInfo.peer_addr[i] = 0xFF;
    peerInfo.channel = 0;
    peerInfo.encrypt = false;
    
    ESP_ERROR_CHECK(esp_now_add_peer(&peerInfo));

    ESP_LOGI(TAG, "Sender Initialized");

    int last_level = -1;

    while (1) {
        int level = gpio_get_level(HALL_SENSOR_GPIO);
        
        // Logic: Level == HALL_DETECT_LEVEL (0) -> Magnet -> OPEN
        //        Level != HALL_DETECT_LEVEL (1) -> No Magnet -> CLOSED
        
        uint8_t new_state = (level == HALL_DETECT_LEVEL) ? 1 : 0; // 1=Open, 0=Closed

        if (new_state != current_state) {
            vTaskDelay(pdMS_TO_TICKS(50)); // Debounce
            int level_check = gpio_get_level(HALL_SENSOR_GPIO);
            uint8_t state_check = (level_check == HALL_DETECT_LEVEL) ? 1 : 0;

            if (state_check == new_state) {
                current_state = new_state;
                
                if (current_state == 1) {
                    // Box Opened
                    ESP_LOGI(TAG, "State: OPEN (Magnet Detected)");
                    send_command(CMD_PLAY);
                    run_open_animation();
                } else {
                    // Box Closed
                    ESP_LOGI(TAG, "State: CLOSED (No Magnet)");
                    send_command(CMD_PAUSE);
                    run_close_animation();
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}


