#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"

constexpr gpio_num_t SDA = GPIO_NUM_21;
constexpr gpio_num_t SCL = GPIO_NUM_22;
i2c_master_bus_handle_t bus_handle = nullptr;

i2c_master_dev_handle_t sensor_handle = nullptr;
constexpr uint8_t SHT3X_ADDR = 0x44;

void init_i2c()
{
    i2c_master_bus_config_t config = {};

    config.i2c_port = I2C_NUM_0;
    config.sda_io_num = SDA;
    config.scl_io_num = SCL;
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.flags.enable_internal_pullup = true;

    // Инициализация шины
    ESP_ERROR_CHECK(
        i2c_new_master_bus(&config, &bus_handle)
    );
}

void init_sensor()
{
    i2c_device_config_t config = {};

    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;  // 7-битная адресация
    config.device_address = SHT3X_ADDR;           // Адрес нашего датчика
    config.scl_speed_hz = 100000;                 // Частота шины при обращении к датчику — 100 кГц

    // регистрируем устройство в драйвере I²C ESP32
    ESP_ERROR_CHECK(
        i2c_master_bus_add_device(
            bus_handle,
            &config,
            &sensor_handle  // Дескриптор конкретного устройства
        )
    );
}

void scan_i2c()
{
    init_i2c();
    printf("I2C: Scanning bus...\n");
    for (uint8_t addr = 0x08; addr <= 0x77; addr++)
    {
        // Проверка наличия устройства по адресу
        esp_err_t result = i2c_master_probe(
            bus_handle,
            addr,
            100
        );
        printf(
            "Address: 0x%02X, result: %s\n",
            addr,
            esp_err_to_name(result)
        );
        // printf("Address: 0x%02X\n", addr);
        // if (result == ESP_OK)
        // {
        //     printf("I2C: Device found at 0x%02X\n", addr);
        // }
    }
    printf("I2C: Scan completed\n");
}

uint8_t calculate_crc(const uint8_t* data, size_t length)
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

void read_sensor()
{
    // Отправка команды
    uint8_t command[2] = {0x24, 0x00};
    ESP_ERROR_CHECK(
        i2c_master_transmit(
            sensor_handle,
            command,
            sizeof(command),
            100
        )
    );

    // Между отправкой и получением необходимо сделать задержку
    vTaskDelay(pdMS_TO_TICKS(30));

    // Получение ответа
    uint8_t data[6] = {};
    ESP_ERROR_CHECK(
        i2c_master_receive(
            sensor_handle,
            data,
            sizeof(data),
            100
        )
    );

    // Sensor data: 0x61 0x4B 0xF7 0x82 0x9D 0x0E
    // Датчик передаёт каждое значение в виде 16-битного беззнакового целого числа, разбитого на два байта
    // printf("Sensor data: ");
    // for (int i = 0; i < 6; i++)
    // {
    //     printf("0x%02X ", data[i]);
    // }
    // printf("\n");
    bool temperature_valid =
        calculate_crc(data, 2) == data[2];

    bool humidity_valid =
        calculate_crc(data + 3, 2) == data[5];

    if (!temperature_valid || !humidity_valid)
    {
        printf("CRC validation failed\n");
        return;
    }

    uint16_t raw_temperature = (static_cast<uint16_t>(data[0]) << 8) | data[1];
    float temperature = -45.0f + 175.0f * raw_temperature / 65535.0f;

    uint16_t raw_humidity = (static_cast<uint16_t>(data[3]) << 8) | data[4];
    float humidity = 100.0f * raw_humidity / 65535.0f;

    printf("Temperature: %.2f C, Humidity: %.2f %%\n", temperature, humidity);
}

extern "C" void app_main()
{
    init_i2c();
    init_sensor();

    while (true)
    {
        read_sensor();
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

    // xTaskCreate(
    //     pwm_task,      // task function
    //     "pwm_task",    // task name
    //     2048,          // task stack size, bytes
    //     nullptr,       // params passed to function
    //     1,             // task priority
    //     nullptr        // pointer to save task descriptor
    //     // 0           // core number
    // );
}
