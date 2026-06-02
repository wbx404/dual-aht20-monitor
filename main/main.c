#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "driver/i2c.h"
#include "mqtt_client.h"
#include "cJSON.h"
#include "aht20.h"

// ===== 修改这三项 =====
#define WIFI_SSID         "VodafoneDW"
#define WIFI_PASS         "Djcwbx413619."
#define MQTT_BROKER_URI   "mqtt://192.168.1.6:1883"
// ======================

#define SAMPLE_INTERVAL_MS  5000

#define I2C_PORT_A   I2C_NUM_0
#define I2C_SDA_A    GPIO_NUM_21
#define I2C_SCL_A    GPIO_NUM_22
#define I2C_PORT_B   I2C_NUM_1
#define I2C_SDA_B    GPIO_NUM_25
#define I2C_SCL_B    GPIO_NUM_26
#define I2C_FREQ_HZ  100000

static const char *TAG = "MAIN";
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAIL_BIT       BIT1
static int s_retry_num = 0;
#define WIFI_MAX_RETRY  5

static esp_mqtt_client_handle_t s_mqtt_client = NULL;
static bool s_mqtt_connected = false;

static aht20_handle_t sensor_a = {
    .port = I2C_PORT_A, .addr = AHT20_I2C_ADDR, .name = "NodeA"
};
static aht20_handle_t sensor_b = {
    .port = I2C_PORT_B, .addr = AHT20_I2C_ADDR, .name = "NodeB"
};

static esp_err_t i2c_bus_init(i2c_port_t port, gpio_num_t sda, gpio_num_t scl)
{
    i2c_config_t conf = {
        .mode             = I2C_MODE_MASTER,
        .sda_io_num       = sda,
        .scl_io_num       = scl,
        .sda_pullup_en    = GPIO_PULLUP_ENABLE,
        .scl_pullup_en    = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_FREQ_HZ,
    };
    ESP_ERROR_CHECK(i2c_param_config(port, &conf));
    ESP_ERROR_CHECK(i2c_driver_install(port, I2C_MODE_MASTER, 0, 0, 0));
    ESP_LOGI(TAG, "I2C port %d 初始化完成", port);
    return ESP_OK;
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                                int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retry_num < WIFI_MAX_RETRY) {
            esp_wifi_connect();
            s_retry_num++;
            ESP_LOGW(TAG, "WiFi重连 第%d次", s_retry_num);
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
        s_mqtt_connected = false;
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "获得IP: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

static void wifi_init(void)
{
    s_wifi_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                        &wifi_event_handler, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                        &wifi_event_handler, NULL, NULL);
    wifi_config_t wifi_config = {
        .sta = { .ssid = WIFI_SSID, .password = WIFI_PASS },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    xEventGroupWaitBits(s_wifi_event_group,
                        WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                        pdFALSE, pdFALSE, portMAX_DELAY);
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base,
                                int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "MQTT已连接");
            s_mqtt_connected = true;
            break;
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "MQTT断开");
            s_mqtt_connected = false;
            break;
        default: break;
    }
}

static void mqtt_init(void)
{
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = MQTT_BROKER_URI,
    };
    s_mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(s_mqtt_client, ESP_EVENT_ANY_ID,
                                    mqtt_event_handler, NULL);
    esp_mqtt_client_start(s_mqtt_client);
}

static void sensor_task(void *pvParameters)
{
    float temp_a, hum_a, temp_b, hum_b;
    while (1) {
        esp_err_t ra = aht20_read(&sensor_a, &temp_a, &hum_a);
        esp_err_t rb = aht20_read(&sensor_b, &temp_b, &hum_b);
        if (ra == ESP_OK && rb == ESP_OK) {
            float dt = temp_a - temp_b;
            float dh = hum_a  - hum_b;
            ESP_LOGI(TAG, "NodeA: %.2f°C %.1f%%  NodeB: %.2f°C %.1f%%  ΔT:%.2f°C",
                     temp_a, hum_a, temp_b, hum_b, dt);
            if (s_mqtt_connected) {
                cJSON *root = cJSON_CreateObject();
                cJSON_AddNumberToObject(root, "temp_a", temp_a);
                cJSON_AddNumberToObject(root, "hum_a",  hum_a);
                cJSON_AddNumberToObject(root, "temp_b", temp_b);
                cJSON_AddNumberToObject(root, "hum_b",  hum_b);
                cJSON_AddNumberToObject(root, "temp_diff", dt);
                cJSON_AddNumberToObject(root, "hum_diff",  dh);
                char *json_str = cJSON_PrintUnformatted(root);
                if (json_str) {
                    esp_mqtt_client_publish(s_mqtt_client,
                        "sensor/environment", json_str, 0, 1, 0);
                    free(json_str);
                }
                cJSON_Delete(root);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(SAMPLE_INTERVAL_MS));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "===== Dual AHT20 Monitor 启动 =====");
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_ERROR_CHECK(i2c_bus_init(I2C_PORT_A, I2C_SDA_A, I2C_SCL_A));
    ESP_ERROR_CHECK(i2c_bus_init(I2C_PORT_B, I2C_SDA_B, I2C_SCL_B));
    // I2C 扫描器 - 诊断用
ESP_LOGI(TAG, "=== 扫描 I2C Bus A (port 0) ===");
for (uint8_t addr = 1; addr < 127; addr++) {
    uint8_t dummy = 0;
    esp_err_t r = i2c_master_write_to_device(I2C_PORT_A, addr,
                    &dummy, 0, pdMS_TO_TICKS(50));
    if (r == ESP_OK) {
        ESP_LOGI(TAG, "发现设备: 0x%02X", addr);
    }
}
ESP_LOGI(TAG, "=== 扫描 I2C Bus B (port 1) ===");
for (uint8_t addr = 1; addr < 127; addr++) {
    uint8_t dummy = 0;
    esp_err_t r = i2c_master_write_to_device(I2C_PORT_B, addr,
                    &dummy, 0, pdMS_TO_TICKS(50));
    if (r == ESP_OK) {
        ESP_LOGI(TAG, "发现设备: 0x%02X", addr);
    }
}
    if (aht20_init(&sensor_a) != ESP_OK) {
    ESP_LOGE(TAG, "NodeA 初始化失败，请检查接线！");
}
    if (aht20_init(&sensor_b) != ESP_OK) {
    ESP_LOGE(TAG, "NodeB 初始化失败，请检查接线！");
}
    wifi_init();

    // I2C 扫描器 - 诊断用（移到这里）
    ESP_LOGI(TAG, "=== 扫描 I2C Bus A (port 0) ===");
    for (uint8_t addr = 1; addr < 127; addr++) {
        uint8_t dummy = 0;
        esp_err_t r = i2c_master_write_to_device(I2C_PORT_A, addr,
                        &dummy, 0, pdMS_TO_TICKS(50));
        if (r == ESP_OK) {
            ESP_LOGI(TAG, "发现设备: 0x%02X", addr);
        }
    }
    ESP_LOGI(TAG, "=== 扫描 I2C Bus B (port 1) ===");
    for (uint8_t addr = 1; addr < 127; addr++) {
        uint8_t dummy = 0;
        esp_err_t r = i2c_master_write_to_device(I2C_PORT_B, addr,
                        &dummy, 0, pdMS_TO_TICKS(50));
        if (r == ESP_OK) {
            ESP_LOGI(TAG, "发现设备: 0x%02X", addr);
        }
    }

    mqtt_init();
    mqtt_init();
    xTaskCreate(sensor_task, "sensor_task", 4096, NULL, 5, NULL);
}