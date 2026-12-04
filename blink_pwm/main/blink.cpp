/*
 * Аппаратный ШИМ (PWM) на ESP32.
 *
 * Цель:
 * Изучение аппаратного контроллера LEDC и плавного
 * управления яркостью светодиода.
 *
 * Принцип работы:
 * - Аппаратный таймер задает частоту и разрядность ШИМ.
 * - Канал LEDC связывает таймер с конкретным GPIO.
 * - Коэффициент заполнения (duty cycle) определяет
 *   долю времени, в течение которого сигнал имеет уровень HIGH.
 * - Увеличение duty приводит к увеличению средней мощности
 *   и яркости светодиода.
 *
 * Параметры:
 * - GPIO23 — выход ШИМ.
 * - Частота: 5000 Гц.
 * - Период сигнала: 200 мкс.
 * - Разрядность: 8 бит (0–255).
 * - Интервал изменения duty: 20 мс.
 *
 * Основные функции:
 * - ledc_timer_config()   — настройка таймера.
 * - ledc_channel_config() — настройка канала.
 * - ledc_set_duty()       — установка нового duty.
 * - ledc_update_duty()    — применение нового duty.
 *
 * Особенности:
 * ШИМ генерируется аппаратно, независимо от выполнения
 * программного кода и задач FreeRTOS.
 * vTaskDelay() определяет скорость изменения яркости,
 * а не частоту самого ШИМ-сигнала.
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

constexpr gpio_num_t LED_PIN = GPIO_NUM_23;
constexpr int MAX_DUTY = 255;

extern "C" void app_main()
{
    // Настройка аппаратного таймера ШИМ
    ledc_timer_config_t timer{};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.timer_num = LEDC_TIMER_0;
    timer.duty_resolution = LEDC_TIMER_8_BIT;
    timer.freq_hz = 5000;
    timer.clk_cfg = LEDC_AUTO_CLK;

    ledc_timer_config(&timer);

    // Настройка канала ШИМ
    ledc_channel_config_t channel{};
    channel.gpio_num = LED_PIN;
    channel.speed_mode = LEDC_LOW_SPEED_MODE;
    channel.channel = LEDC_CHANNEL_0;
    channel.timer_sel = LEDC_TIMER_0;
    channel.duty = 0;

    ledc_channel_config(&channel);

    while (true)
    {
        // Увеличение яркости
        for (int i = 0; i <= MAX_DUTY; i++)
        {
            ledc_set_duty(
                LEDC_LOW_SPEED_MODE,
                LEDC_CHANNEL_0,
                i
            );

            ledc_update_duty(
                LEDC_LOW_SPEED_MODE,
                LEDC_CHANNEL_0
            );

            vTaskDelay(pdMS_TO_TICKS(20));
        }

        // Уменьшение яркости
        for (int i = MAX_DUTY; i >= 0; i--)
        {
            ledc_set_duty(
                LEDC_LOW_SPEED_MODE,
                LEDC_CHANNEL_0,
                i
            );

            ledc_update_duty(
                LEDC_LOW_SPEED_MODE,
                LEDC_CHANNEL_0
            );

            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
}
