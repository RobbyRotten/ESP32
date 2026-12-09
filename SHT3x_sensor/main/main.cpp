#include <cmath>
#include <cstdio>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "drivers/sht3x.h"

constexpr gpio_num_t SDA = GPIO_NUM_21;
constexpr gpio_num_t SCL = GPIO_NUM_22;
constexpr uint8_t SHT3X_ADDR = 0x44;
constexpr gpio_num_t HEATER_PIN = GPIO_NUM_23;  // using LED instead of heater

constexpr float TARGET_TEMPERATURE = 25.0f;
constexpr float HYSTERESIS = 0.5f;


// ограничивает доступность имени переменной пределами текущей единицы трансляции
static i2c_master_bus_handle_t bus_handle = nullptr;
static QueueHandle_t sensor_queue = nullptr;

struct SensorReading
{
    float temperature;
    float humidity;
    esp_err_t status;
};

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

void sensor_task(void* params)
{
    SHT3x* sensor = static_cast<SHT3x*>(params);

    while (true)
    {
        SensorReading reading = {};

        // Обращение через указатель
        reading.status = sensor->read(
            reading.temperature,
            reading.humidity
        );

        xQueueOverwrite(sensor_queue, &reading);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

void control_task(void* params)
{
    bool heater_enabled = false;

    while (true)
    {
        SensorReading reading = {};

        BaseType_t result = xQueueReceive(
            sensor_queue,
            &reading,
            pdMS_TO_TICKS(5000)
        );

        if (result != pdTRUE)
        {
            heater_enabled = false;
            gpio_set_level(HEATER_PIN, 0);

            printf("Sensor reading timeout. Heater OFF\n");
            continue;
        }

        if (reading.status != ESP_OK)
        {
            heater_enabled = false;
            gpio_set_level(HEATER_PIN, 0);

            printf(
                "Sensor reading failed: %s. Heater OFF\n",
                esp_err_to_name(reading.status)
            );
            continue;
        }

        if (!std::isfinite(reading.temperature))
        {
            heater_enabled = false;
            gpio_set_level(HEATER_PIN, 0);

            printf("Invalid temperature. Heater OFF\n");
            continue;
        }

        if (reading.temperature <= TARGET_TEMPERATURE - HYSTERESIS)
        {
            heater_enabled = true;
        }
        else if (reading.temperature >= TARGET_TEMPERATURE + HYSTERESIS)
        {
            heater_enabled = false;
        }

        gpio_set_level(HEATER_PIN, heater_enabled);

        printf(
            "Temperature: %.2f C, Humidity: %.2f %%. Heater %s\n",
            reading.temperature,
            reading.humidity,
            heater_enabled ? "ON" : "OFF"
        );
    }
}

extern "C" void app_main()
{
    ESP_ERROR_CHECK(gpio_reset_pin(HEATER_PIN));
    ESP_ERROR_CHECK(gpio_set_level(HEATER_PIN, 0));
    ESP_ERROR_CHECK(
        gpio_set_direction(HEATER_PIN, GPIO_MODE_OUTPUT)
    );

    sensor_queue = xQueueCreate(
        1,
        sizeof(SensorReading)
    );

    if (sensor_queue == nullptr)
    {
        printf("Failed to create queue\n");
        return;
    }

    init_i2c();

    static SHT3x sensor;
    ESP_ERROR_CHECK(sensor.init(bus_handle, SHT3X_ADDR));

    BaseType_t result_sensor_task = xTaskCreate(
        sensor_task,
        "sensor_task",
        4096,
        &sensor,
        1,
        nullptr
    );
    if (result_sensor_task != pdPASS)
    {
        printf("Failed to create sensor task\n");
        return;
    }

    BaseType_t result_control_task = xTaskCreate(
        control_task,
        "control_task",
        4096,
        nullptr,
        1,
        nullptr
    );
    if (result_control_task != pdPASS)
    {
        printf("Failed to create control task\n");
        return;
    }
}
