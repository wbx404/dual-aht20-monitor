#include "aht20.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "AHT20";

#define AHT20_CMD_INIT      0xBE
#define AHT20_CMD_MEASURE   0xAC
#define I2C_TIMEOUT_MS      100

esp_err_t aht20_init(aht20_handle_t *handle)
{
    uint8_t init_cmd[] = {AHT20_CMD_INIT, 0x08, 0x00};
    esp_err_t ret = i2c_master_write_to_device(
        handle->port, handle->addr,
        init_cmd, sizeof(init_cmd),
        pdMS_TO_TICKS(I2C_TIMEOUT_MS)
    );
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "[%s] 初始化失败: %s", handle->name, esp_err_to_name(ret));
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_LOGI(TAG, "[%s] 初始化成功 (I2C port %d)", handle->name, handle->port);
    return ESP_OK;
}

esp_err_t aht20_read(aht20_handle_t *handle, float *temperature, float *humidity)
{
    uint8_t meas_cmd[] = {AHT20_CMD_MEASURE, 0x33, 0x00};
    esp_err_t ret = i2c_master_write_to_device(
        handle->port, handle->addr,
        meas_cmd, sizeof(meas_cmd),
        pdMS_TO_TICKS(I2C_TIMEOUT_MS)
    );
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "[%s] 触发测量失败: %s", handle->name, esp_err_to_name(ret));
        return ret;
    }

    vTaskDelay(pdMS_TO_TICKS(80));

    uint8_t data[6] = {0};
    ret = i2c_master_read_from_device(
        handle->port, handle->addr,
        data, sizeof(data),
        pdMS_TO_TICKS(I2C_TIMEOUT_MS)
    );
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "[%s] 读取失败: %s", handle->name, esp_err_to_name(ret));
        return ret;
    }

    if (data[0] & 0x80) {
        ESP_LOGW(TAG, "[%s] 传感器忙", handle->name);
        return ESP_ERR_TIMEOUT;
    }

    uint32_t raw_hum  = ((uint32_t)data[1] << 12)
                      | ((uint32_t)data[2] << 4)
                      | (data[3] >> 4);
    uint32_t raw_temp = (((uint32_t)data[3] & 0x0F) << 16)
                      | ((uint32_t)data[4] << 8)
                      | data[5];

    *humidity    = (float)raw_hum  / 1048576.0f * 100.0f;
    *temperature = (float)raw_temp / 1048576.0f * 200.0f - 50.0f;

    return ESP_OK;
}