#include "sht3x.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstdio>

uint8_t SHT3x::calculate_crc(
    const uint8_t* data,
    size_t length
)
{
    uint8_t crc = 0xFF;

    for (size_t i = 0; i < length; i++)
    {
        crc ^= data[i];

        for (int bit = 0; bit < 8; bit++)
        {
            if (crc & 0x80)
            {
                crc = (crc << 1) ^ 0x31;
            }
            else
            {
                crc = crc << 1;
            }
        }
    }

    return crc;
}

esp_err_t SHT3x::init(
    i2c_master_bus_handle_t bus_handle,
    uint8_t address
)
{
    if (sensor_handle != nullptr)
    {
        return ESP_ERR_INVALID_STATE;
    }

    i2c_device_config_t config = {};

    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;  // 7-битная адресация
    config.device_address = address;              // Адрес нашего датчика
    config.scl_speed_hz = 100000;                 // Частота шины при обращении к датчику — 100 кГц

    // регистрируем устройство в драйвере I²C ESP32
    
    return i2c_master_bus_add_device(
        bus_handle,
        &config,
        &sensor_handle  // Дескриптор конкретного устройства
    );
}

esp_err_t SHT3x::read(
    float& temperature,
    float& humidity
)
{
    if (sensor_handle == nullptr)
    {
        return ESP_ERR_INVALID_STATE;
    }

    // Отправка команды
    uint8_t command[2] = {0x24, 0x00};
    
    esp_err_t err_send = i2c_master_transmit(
        sensor_handle,
        command,
        sizeof(command),
        100
    );
    if (err_send != ESP_OK)
    {
        return err_send;
    }

    // Между отправкой и получением необходимо сделать задержку
    vTaskDelay(pdMS_TO_TICKS(30));

    // Получение ответа
    uint8_t data[6] = {};
    esp_err_t err_receive = i2c_master_receive(
        sensor_handle,
        data,
        sizeof(data),
        100
    );
    if (err_receive != ESP_OK)
    {
        return err_receive;
    }

    bool temperature_valid =
        calculate_crc(data, 2) == data[2];

    bool humidity_valid =
        calculate_crc(data + 3, 2) == data[5];

    if (!temperature_valid || !humidity_valid)
    {
        printf("CRC validation failed\n");
        return ESP_ERR_INVALID_CRC;
    }

    uint16_t raw_temperature = (static_cast<uint16_t>(data[0]) << 8) | data[1];
    temperature = -45.0f + 175.0f * raw_temperature / 65535.0f;

    uint16_t raw_humidity = (static_cast<uint16_t>(data[3]) << 8) | data[4];
    humidity = 100.0f * raw_humidity / 65535.0f;

    return ESP_OK;
}

SHT3x::~SHT3x()
{
    if (sensor_handle != nullptr)
    {
        i2c_master_bus_rm_device(sensor_handle);
    }
}