#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "driver/ledc.h"
#include "esp_adc/adc_oneshot.h"
#include "mqtt_client.h"

// Wi-Fi Details
#define WIFI_SSID           "Wokwi-GUEST"
#define WIFI_PASS           ""

// Hardware Pins
#define LED_PIN             GPIO_NUM_2
#define POT_CHANNEL         ADC_CHANNEL_6  // GPIO 34

// LEDC (PWM) Configuration
#define LEDC_TIMER          LEDC_TIMER_0
#define LEDC_MODE           LEDC_LOW_SPEED_MODE
#define LEDC_CHANNEL        LEDC_CHANNEL_0
#define LEDC_DUTY_RES       LEDC_TIMER_8_BIT // 8-bit resolution (0 - 255)
#define LEDC_FREQUENCY      5000             // 5 kHz PWM frequency

// MQTT Broker & Topics
#define BROKER_URI          "mqtt://broker.hivemq.com:1883"
#define TOPIC_LED_BRIGHT    "priya/esp32/led/brightness" // HTML -> ESP32 (0 to 100)
#define TOPIC_SENSOR        "priya/esp32/sensor/pot"     // ESP32 -> HTML (0 to 4095)

static bool is_mqtt_connected = false;
static esp_mqtt_client_handle_t mqtt_client;
static adc_oneshot_unit_handle_t adc1_handle;

// Helper function to set LED brightness (0% to 100%)
void set_led_brightness(int percentage)
{
    if (percentage < 0) percentage = 0;
    if (percentage > 100) percentage = 100;

    // Map 0-100% to 0-255 (8-bit duty cycle)
    uint32_t duty = (percentage * 255) / 100;
    ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, duty);
    ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);
    printf("[PWM] LED Brightness set to %d%% (Duty: %lu/255)\n", percentage, duty);
}

// 1. MQTT Event Handler
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            printf("[MQTT] Connected to HiveMQ!\n");
            is_mqtt_connected = true;
            esp_mqtt_client_subscribe(mqtt_client, TOPIC_LED_BRIGHT, 0);
            break;

        case MQTT_EVENT_DISCONNECTED:
            printf("[MQTT] Disconnected!\n");
            is_mqtt_connected = false;
            break;

        case MQTT_EVENT_DATA:
            if (strncmp(event->topic, TOPIC_LED_BRIGHT, event->topic_len) == 0) {
                // Copy payload safely into a null-terminated string
                char buf[8] = {0};
                int len = event->data_len < sizeof(buf) - 1 ? event->data_len : sizeof(buf) - 1;
                memcpy(buf, event->data, len);

                int brightness = atoi(buf); // Convert string "75" to integer 75
                set_led_brightness(brightness);
            }
            break;

        default:
            break;
    }
}

void mqtt_app_start(void)
{
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = BROKER_URI,
    };
    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(mqtt_client);
}

// 2. Task: Read Potentiometer every 500ms for smoother graph updates
void send_sensor_task(void *pvParameters)
{
    int adc_raw = 0;
    char msg[16];

    while (1) {
        if (is_mqtt_connected) {
            adc_oneshot_read(adc1_handle, POT_CHANNEL, &adc_raw);
            snprintf(msg, sizeof(msg), "%d", adc_raw);
            esp_mqtt_client_publish(mqtt_client, TOPIC_SENSOR, msg, 0, 0, 0);
        }
        vTaskDelay(pdMS_TO_TICKS(500)); // 0.5 second interval
    }
}

// 3. Wi-Fi Event Handler
static void wifi_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        is_mqtt_connected = false;
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        mqtt_app_start();
    }
}

void wifi_init(void)
{
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL);

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
        },
    };
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    esp_wifi_start();
}

// 4. Configure PWM (LEDC)
void pwm_init(void)
{
    ledc_timer_config_t ledc_timer = {
        .speed_mode       = LEDC_MODE,
        .duty_resolution  = LEDC_DUTY_RES,
        .timer_num        = LEDC_TIMER,
        .freq_hz          = LEDC_FREQUENCY,
        .clk_cfg          = LEDC_AUTO_CLK
    };
    ledc_timer_config(&ledc_timer);

    ledc_channel_config_t ledc_channel = {
        .speed_mode     = LEDC_MODE,
        .channel        = LEDC_CHANNEL,
        .timer_sel      = LEDC_TIMER,
        .intr_type      = LEDC_INTR_DISABLE,
        .gpio_num       = LED_PIN,
        .duty           = 0, // Start with LED OFF
        .hpoint         = 0
    };
    ledc_channel_config(&ledc_channel);
}

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    pwm_init();

    adc_oneshot_unit_init_cfg_t init_config1 = {
        .unit_id = ADC_UNIT_1,
    };
    adc_oneshot_new_unit(&init_config1, &adc1_handle);

    adc_oneshot_chan_cfg_t config = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = ADC_ATTEN_DB_12,
    };
    adc_oneshot_config_channel(adc1_handle, POT_CHANNEL, &config);

    wifi_init();
    xTaskCreate(send_sensor_task, "send_sensor_task", 4096, NULL, 5, NULL);
}