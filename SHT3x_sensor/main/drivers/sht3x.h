#pragma once

#include "driver/i2c_master.h"

class SHT3x
{
private:
    i2c_master_dev_handle_t sensor_handle = nullptr;

    static uint8_t calculate_crc(
        const uint8_t* data,
        size_t length
    );

public:
    SHT3x() = default;
    ~SHT3x();

    SHT3x(const SHT3x&) = delete;
    SHT3x& operator=(const SHT3x&) = delete;

    esp_err_t init(
        i2c_master_bus_handle_t bus_handle,
        uint8_t address = 0x44
    );

    esp_err_t read(
        float& temperature,
        float& humidity
    );
};