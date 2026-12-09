#include <cstdio>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "controllers/thermostat_controller.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "drivers/sht3x.h"
#include "drivers/ssd1306.h"

constexpr gpio_num_t SDA = GPIO_NUM_21;
constexpr gpio_num_t SCL = GPIO_NUM_22;
constexpr uint8_t SHT3X_ADDR = 0x44;
constexpr uint8_t OLED_ADDR = 0x3C;
constexpr gpio_num_t HEATER_PIN = GPIO_NUM_23;  // using LED instead of heater

constexpr float TARGET_TEMPERATURE = 25.0f;
constexpr float HYSTERESIS = 0.5f;

static i2c_master_dev_handle_t oled_handle = nullptr;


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
    ThermostatController controller(
        TARGET_TEMPERATURE,
        HYSTERESIS
    );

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
            controller.reset();
            gpio_set_level(HEATER_PIN, 0);

            printf("Sensor reading timeout. Heater OFF\n");
            continue;
        }

        if (reading.status != ESP_OK)
        {
            controller.reset();
            gpio_set_level(HEATER_PIN, 0);

            printf(
                "Sensor reading failed: %s. Heater OFF\n",
                esp_err_to_name(reading.status)
            );
            continue;
        }

        const bool heater_enabled =
            controller.update(reading.temperature);

        gpio_set_level(HEATER_PIN, heater_enabled);

        printf(
            "Temperature: %.2f C, Humidity: %.2f %%. Heater %s\n",
            reading.temperature,
            reading.humidity,
            heater_enabled ? "ON" : "OFF"
        );
    }
}

void init_oled()
{
    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = OLED_ADDR;
    dev_cfg.scl_speed_hz = 100000;

    ESP_ERROR_CHECK(
        i2c_master_bus_add_device(
            bus_handle,
            &dev_cfg,
            &oled_handle
        )
    );
}

esp_err_t oled_send_command(uint8_t command)
{
    uint8_t data[] = {0x00, command};

    return i2c_master_transmit(
        oled_handle,
        data,
        sizeof(data),
        100
    );
}

void test_oled()
{
    const uint8_t commands[] = {
        0xAE,        // Display OFF
        0xD5, 0x80,  // Clock frequency
        0xA8, 0x3F,  // Multiplex ratio: 64 rows
        0xD3, 0x00,  // Display offset
        0x40,        // Start line
        0x8D, 0x14,  // Enable charge pump
        0x20, 0x00,  // Horizontal addressing
        0xA1,        // Segment remap
        0xC8,        // COM scan direction
        0xDA, 0x12,  // COM pins configuration
        0x81, 0x7F,  // Contrast
        0xD9, 0xF1,  // Pre-charge period
        0xDB, 0x20,  // VCOMH level
        0x2E,        // Disable scrolling
        0xA6,        // Normal display
        0xA5,        // Turn on all pixels
        0xAF         // Display ON
    };

    for (uint8_t command : commands)
    {
        ESP_ERROR_CHECK(oled_send_command(command));
    }

    vTaskDelay(pdMS_TO_TICKS(3000));

    ESP_ERROR_CHECK(oled_send_command(0xAE));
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

    static SSD1306 display;
    ESP_ERROR_CHECK(display.init(bus_handle));

    display.clear();

    display.draw_line(0, 0, 127, 63);
    display.draw_line(127, 0, 0, 63);

    display.draw_line(0, 0, 127, 0);
    display.draw_line(0, 63, 127, 63);
    display.draw_line(0, 0, 0, 63);
    display.draw_line(127, 0, 127, 63);

    ESP_ERROR_CHECK(display.update());

    // BaseType_t result_sensor_task = xTaskCreate(
    //     sensor_task,
    //     "sensor_task",
    //     4096,
    //     &sensor,
    //     1,
    //     nullptr
    // );
    // if (result_sensor_task != pdPASS)
    // {
    //     printf("Failed to create sensor task\n");
    //     return;
    // }

    // BaseType_t result_control_task = xTaskCreate(
    //     control_task,
    //     "control_task",
    //     4096,
    //     nullptr,
    //     1,
    //     nullptr
    // );
    // if (result_control_task != pdPASS)
    // {
    //     printf("Failed to create control task\n");
    //     return;
    // }
}
