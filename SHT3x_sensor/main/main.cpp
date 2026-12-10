#include <cmath>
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

esp_err_t display_stat(
    SSD1306* display,
    float temperature,
    float humidity,
    float target_temperature,
    bool is_heating
)
{
    if (display == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    
    char buffer[32];

    display->clear();

    display->draw_string(0, 4, "THERMOSTAT");
    display->draw_string(110, 4, is_heating ? "ON" : "OFF");

    display->draw_line(0, 14, 127, 14);

    snprintf(buffer, sizeof(buffer), "T: %.1f C", temperature);
    display->draw_string(0, 20, buffer, 2);

    snprintf(buffer, sizeof(buffer), "RH: %.1f%%", humidity);
    display->draw_string(0, 38, buffer, 2);

    snprintf(buffer, sizeof(buffer), "TARGET: %.1f C", target_temperature);
    display->draw_string(0, 56, buffer);

    esp_err_t result_display = display->update();

    if (result_display != ESP_OK)
    {
        printf("Display error: %s\n", esp_err_to_name(result_display));
    }

    return result_display;
}

esp_err_t display_error(
    SSD1306* display,
    const char* message,
    esp_err_t error
)
{
    printf(
        "System error: %s (%s)\n",
        message,
        esp_err_to_name(error)
    );

    if (display == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    char buffer[32];

    display->clear();

    display->draw_string(0, 4, "SYSTEM ERROR", 1);
    display->draw_line(0, 14, 127, 14);

    display->draw_string(0, 20, message, 2);

    snprintf(
        buffer,
        sizeof(buffer),
        "CODE: 0X%X",
        static_cast<unsigned int>(error)
    );

    display->draw_string(0, 40, buffer);
    display->draw_string(0, 56, "HEATER OFF");

    esp_err_t result_display = display->update();

    if (result_display != ESP_OK)
    {
        printf("Display error: %s\n", esp_err_to_name(result_display));
    }

    return result_display;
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
    SSD1306* display = static_cast<SSD1306*>(params);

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

            display_error(display, "TIMEOUT", ESP_ERR_TIMEOUT);
            continue;
        }

        if (reading.status != ESP_OK)
        {
            controller.reset();
            gpio_set_level(HEATER_PIN, 0);

            display_error(display, "SHT3X FAIL", reading.status);
            continue;
        }

        const bool heater_enabled =
            controller.update(reading.temperature);

        gpio_set_level(HEATER_PIN, heater_enabled);

        if (
            !std::isfinite(reading.temperature) ||
            !std::isfinite(reading.humidity) ||
            reading.humidity < 0.0f ||
            reading.humidity > 100.0f
        )
        {
            controller.reset();
            gpio_set_level(HEATER_PIN, 0);

            display_error(
                display,
                "BAD DATA",
                ESP_ERR_INVALID_RESPONSE
            );

            continue;
        }

        display_stat(
            display,
            reading.temperature,
            reading.humidity,
            controller.get_target_temperature(),
            heater_enabled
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

    init_i2c();

    static SSD1306 display;

    esp_err_t display_status = display.init(
        bus_handle,
        OLED_ADDR
    );

    SSD1306* display_ptr = nullptr;

    if (display_status == ESP_OK)
    {
        display_ptr = &display;
    }
    else
    {
        printf(
            "OLED init failed: %s\n",
            esp_err_to_name(display_status)
        );
    }

    sensor_queue = xQueueCreate(
        1,
        sizeof(SensorReading)
    );

    if (sensor_queue == nullptr)
    {
        display_error(display_ptr, "QUEUE FAIL", ESP_ERR_NO_MEM);
        return;
    }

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
        display_error(display_ptr, "SENS TASK", ESP_ERR_INVALID_STATE);
        return;
    }

    BaseType_t result_control_task = xTaskCreate(
        control_task,
        "control_task",
        4096,
        display_ptr,
        1,
        nullptr
    );
    if (result_control_task != pdPASS)
    {
        display_error(display_ptr, "CTRL TASK", ESP_ERR_INVALID_STATE);
        return;
    }
}
