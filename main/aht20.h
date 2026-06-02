#pragma once

#include "driver/i2c.h"
#include "esp_err.h"

#define AHT20_I2C_ADDR  0x38

typedef struct {
    i2c_port_t  port;
    uint8_t     addr;
    const char *name;
} aht20_handle_t;

esp_err_t aht20_init(aht20_handle_t *handle);
esp_err_t aht20_read(aht20_handle_t *handle, float *temperature, float *humidity);