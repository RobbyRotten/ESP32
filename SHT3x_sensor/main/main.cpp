#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "driver/i2c_master.h"
#include "drivers/sht3x.h"

constexpr gpio_num_t SDA = GPIO_NUM_21;
constexpr gpio_num_t SCL = GPIO_NUM_22;
i2c_master_bus_handle_t bus_handle = nullptr;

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

extern "C" void app_main()
{

    init_i2c();

    SHT3x sensor;
    ESP_ERROR_CHECK(sensor.init(bus_handle, SHT3X_ADDR));

    while (true)
    {
        float temperature;
        float humidity;
        
        esp_err_t result = sensor.read(
            temperature,
            humidity
        );

        if (result == ESP_OK)
        {
            printf(
                "Temperature: %.2f C, Humidity: %.2f %%\n",
                temperature,
                humidity
            );
        } 
        else
        {
            printf("Sensor reading failed\n");
        }

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
