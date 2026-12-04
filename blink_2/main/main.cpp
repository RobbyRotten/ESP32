#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"

constexpr gpio_num_t LED_1 = GPIO_NUM_22;
constexpr gpio_num_t LED_2 = GPIO_NUM_23;
constexpr gpio_num_t BTN = GPIO_NUM_17;

// FreeRTOS требует, чтобы функция задачи принимала аргумент типа void* и возвращала void
void blink_task_1(void* pvParameters)
{
    while (true)
    {
        gpio_set_level(LED_1, 1);
        vTaskDelay(pdMS_TO_TICKS(500));

        gpio_set_level(LED_1, 0);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void blink_task_2(void* pvParameters)
{
    while (true)
    {
        gpio_set_level(LED_2, 1);
        vTaskDelay(pdMS_TO_TICKS(1500));

        gpio_set_level(LED_2, 0);
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
}

void log_entry(void* pvParameters)
{
    while (true)
    {
        int64_t time_us = esp_timer_get_time();
        printf("Working for %.2lld microseconds\n", time_us);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void watch_button_click(void* params)
{
    int prev_level = gpio_get_level(BTN);
    int btn_level = 0;
    int64_t prev_time = 0;

    while (true)
    {
        int level = gpio_get_level(BTN);
        int64_t cur_time = esp_timer_get_time();
        int64_t delta_ms = (cur_time - prev_time) / 1000;

        if (level != prev_level && delta_ms > 100)
        {
            printf("Level changed: %d\n", level);
            if (level == 0 && prev_level == 1)
            {
                btn_level = !btn_level;
                gpio_set_level(LED_2, btn_level);
            }
            prev_level = level;
            prev_time = cur_time;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

extern "C" void app_main(void)
{
    gpio_reset_pin(LED_1);
    gpio_reset_pin(LED_2);
    gpio_reset_pin(BTN);

    gpio_set_direction(LED_1, GPIO_MODE_OUTPUT);
    gpio_set_direction(LED_2, GPIO_MODE_OUTPUT);
    gpio_set_direction(BTN, GPIO_MODE_INPUT);  // reading signal

    gpio_set_pull_mode(BTN, GPIO_PULLUP_ONLY);  // configuring internal pullup resistor

    xTaskCreate(
        blink_task_1,  // task function
        "blink_1",     // task name
        2048,          // task stack size, bytes
        nullptr,       // params passed to function
        1,             // task priority
        nullptr        // pointer to save task descriptor
        // 0           // core number
    );

    // xTaskCreate(
    //     blink_task_2,
    //     "blink_2",
    //     2048,
    //     nullptr,
    //     1,
    //     nullptr
    // );

    xTaskCreate(
        log_entry,
        "log_entry",
        2048,
        nullptr,
        1,
        nullptr
    );

    xTaskCreate(
        watch_button_click,
        "watch_button_click",
        2048,
        nullptr,
        1,
        nullptr
    );
}