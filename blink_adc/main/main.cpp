/*
 * Регулировка яркости светодиода потенциометром.
 * ADC + LEDC + FreeRTOS.
 *
 * Цель:
 * Изучение аналого-цифрового преобразования и управления
 * аппаратным ШИМ на основании аналогового входного сигнала.
 *
 * Принцип работы:
 * - Потенциометр работает как делитель напряжения.
 * - АЦП преобразует аналоговое напряжение в цифровое значение.
 * - Полученное значение используется как duty cycle ШИМ.
 * - LEDC аппаратно генерирует выходной сигнал.
 *
 * Подключение:
 * - Потенциометр: 3.3V, GND, средний контакт — GPIO4.
 * - Светодиод: GPIO23 через токоограничивающий резистор.
 *
 * Параметры ADC:
 * - Модуль: ADC_UNIT_2.
 * - Канал: ADC_CHANNEL_0 (GPIO4).
 * - Разрядность: 12 бит (0–4095).
 * - Аттенюация: ADC_ATTEN_DB_12.
 * - Режим: Oneshot (измерение по запросу).
 *
 * Параметры PWM:
 * - Частота: 5000 Гц.
 * - Разрядность: 12 бит (0–4095).
 * - Таймер: LEDC_TIMER_0.
 * - Канал: LEDC_CHANNEL_0.
 *
 * Основные функции ADC:
 * - adc_oneshot_new_unit()       — инициализация модуля.
 * - adc_oneshot_config_channel() — настройка канала.
 * - adc_oneshot_read()           — считывание значения.
 *
 * Особенности:
 * - ADC и LEDC имеют одинаковую разрядность, поэтому
 *   значение ADC можно напрямую передавать в duty.
 * - ADC может иметь шум и нелинейность.
 * - Для стабилизации показаний можно использовать усреднение.
 * - ADC2 классического ESP32 конфликтует с Wi-Fi.
 * - Инициализация периферии выполняется один раз.
 * - Периодические измерения выполняются в задаче FreeRTOS.
 *
 * Практическое применение:
 * - Считывание аналоговых датчиков.
 * - Управление мощностью нагревателей.
 * - Регулировка оборотов двигателей и вентиляторов.
 * - Управление исполнительными устройствами.
 */

#include "esp_adc/adc_oneshot.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

constexpr gpio_num_t LED = GPIO_NUM_23;
constexpr adc_unit_t ADC_UNIT = ADC_UNIT_2;
constexpr adc_channel_t ADC_CHANNEL = ADC_CHANNEL_0;  // pin D4
constexpr int MAX_DUTY = 4095;

constexpr int ADC_BUF_SIZE = 16;
int adc_measurements[ADC_BUF_SIZE]{};
int measurement_index = 0;

void pwm_task(void* pvParameters)
{
    ledc_timer_config_t timer_conf = {
        .speed_mode = LEDC_LOW_SPEED_MODE,    // Режим работы контроллера LEDC
        .duty_resolution = LEDC_TIMER_12_BIT, // Разрядность ШИМ (0–4095)
        .timer_num = LEDC_TIMER_0,            // Номер аппаратного таймера
        .freq_hz = 5000,                      // Частота ШИМ в Гц
        .clk_cfg = LEDC_AUTO_CLK,             // Автоматический выбор источника тактирования
        .deconfigure = false,                 // Настроить таймер, а не освободить его
    };
    // Драйвер считывает содержимое структуры и настраивает аппаратные регистры контроллера LEDC, а также необходимое внутреннее состояние драйвера.
    ESP_ERROR_CHECK(ledc_timer_config(&timer_conf));

    ledc_channel_config_t ledc_conf = {
        .gpio_num = LED,                             // GPIO, на который выводим ШИМ-сигнал
        .speed_mode = LEDC_LOW_SPEED_MODE,          // Режим LEDC, должен совпадать с таймером
        .channel = LEDC_CHANNEL_0,                  // Номер канала LEDC
        .intr_type = LEDC_INTR_DISABLE,             // Прерывания для канала не используем
        .timer_sel = LEDC_TIMER_0,                  // К какому таймеру привязан канал
        .duty = 2048,                               // Начальный duty cycle (примерно 50% из 0–4095)
        .hpoint = 0,                                // Сдвиг начала импульса; 0 = без сдвига
        .sleep_mode = LEDC_SLEEP_MODE_NO_ALIVE_NO_PD, // Поведение LEDC в sleep-режиме
        .flags = {
            .output_invert = 0                      // Не инвертировать выходной сигнал
        },
        .deconfigure = false,                       // Настроить канал, а не освобождать его
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_conf));

    while (true)
    {
        for (int i = 0; i <= MAX_DUTY; i++)
        {
            // Программа подготавливает параметры, а аппаратная периферия применяет их в подходящий момент. 
            // При этом именно аппаратная синхронизация обеспечивает корректную смену сигнала, а не само разделение программных функций.
            // set
            ESP_ERROR_CHECK(
                ledc_set_duty(
                    LEDC_LOW_SPEED_MODE,
                    LEDC_CHANNEL_0,
                    i
                )
            );
            // update
            ESP_ERROR_CHECK(
                ledc_update_duty(
                    LEDC_LOW_SPEED_MODE,
                    LEDC_CHANNEL_0
                )
            );
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        for (int i = MAX_DUTY; i >= 0; i--)
        {
            ESP_ERROR_CHECK(
                // set & update can be used
                ledc_set_duty_and_update(
                    LEDC_LOW_SPEED_MODE, // Режим LEDC
                    LEDC_CHANNEL_0,      // Канал
                    i,                   // Новое значение duty
                    0                    // hpoint
                )
            );
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
}

adc_oneshot_unit_handle_t init_adc()
{
    // Это указатель на внутреннюю структуру драйвера. 
    // Через него мы в дальнейшем обращаемся к инициализированному модулю АЦП.
    adc_oneshot_unit_handle_t adc_handle = nullptr;

    adc_oneshot_unit_init_cfg_t adc_config = {
        .unit_id = ADC_UNIT,               // Выбор аппаратного модуля ADC1 или ADC2
        .clk_src = ADC_RTC_CLK_SRC_DEFAULT,  // Источник тактирования
        .ulp_mode = ADC_ULP_MODE_DISABLE     // Использование сопроцессора сверхнизкого энергопотребления
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&adc_config, &adc_handle));

    adc_oneshot_chan_cfg_t channel_config = {
        .atten = ADC_ATTEN_DB_12,    // ослабление входного сигнала
        .bitwidth = ADC_BITWIDTH_12  // разрядность АЦП
    };
    ESP_ERROR_CHECK(
        adc_oneshot_config_channel(
            adc_handle,      // Полученный ранее handle
            ADC_CHANNEL,     // Номер канала АЦП
            &channel_config  // Указатель на конфигурацию канала
        )
    );
    return adc_handle;
}

void init_pwm()
{
    ledc_timer_config_t timer_conf = {
        .speed_mode = LEDC_LOW_SPEED_MODE,    // Режим работы контроллера LEDC
        .duty_resolution = LEDC_TIMER_12_BIT, // Разрядность ШИМ (0–4095)
        .timer_num = LEDC_TIMER_0,            // Номер аппаратного таймера
        .freq_hz = 5000,                      // Частота ШИМ в Гц
        .clk_cfg = LEDC_AUTO_CLK,             // Автоматический выбор источника тактирования
        .deconfigure = false,                 // Настроить таймер, а не освободить его
    };
    // Драйвер считывает содержимое структуры и настраивает аппаратные регистры контроллера LEDC, а также необходимое внутреннее состояние драйвера.
    ESP_ERROR_CHECK(ledc_timer_config(&timer_conf));

    ledc_channel_config_t ledc_conf = {
        .gpio_num = LED,                             // GPIO, на который выводим ШИМ-сигнал
        .speed_mode = LEDC_LOW_SPEED_MODE,          // Режим LEDC, должен совпадать с таймером
        .channel = LEDC_CHANNEL_0,                  // Номер канала LEDC
        .intr_type = LEDC_INTR_DISABLE,             // Прерывания для канала не используем
        .timer_sel = LEDC_TIMER_0,                  // К какому таймеру привязан канал
        .duty = 2048,                               // Начальный duty cycle (примерно 50% из 0–4095)
        .hpoint = 0,                                // Сдвиг начала импульса; 0 = без сдвига
        .sleep_mode = LEDC_SLEEP_MODE_NO_ALIVE_NO_PD, // Поведение LEDC в sleep-режиме
        .flags = {
            .output_invert = 0                      // Не инвертировать выходной сигнал
        },
        .deconfigure = false,                       // Настроить канал, а не освобождать его
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_conf));

    // Инициализация сервиса аппаратного изменения duty
    ESP_ERROR_CHECK(ledc_fade_func_install(0));
}

int get_adc_average(int input)
{
    adc_measurements[measurement_index] = input;
    measurement_index = (measurement_index + 1) % ADC_BUF_SIZE;

    int sum = 0;
    for (int i = 0; i < ADC_BUF_SIZE; i++)
    {
        sum += adc_measurements[i];
    }
    return sum / ADC_BUF_SIZE;
}

void watch_adc(void* pvParameters)
{
    adc_oneshot_unit_handle_t adc_handle = init_adc();
    init_pwm();

    int adc_value = 0;
    while (true)
    {
        ESP_ERROR_CHECK(
            adc_oneshot_read(
                adc_handle,
                ADC_CHANNEL,
                &adc_value
            )
        );
        int avg = get_adc_average(adc_value);
        printf("ADC value: %d, average: %d\n", adc_value, avg);        
        ESP_ERROR_CHECK(
            // set & update can be used
            ledc_set_duty_and_update(
                LEDC_LOW_SPEED_MODE, // Режим LEDC
                LEDC_CHANNEL_0,      // Канал
                avg,                 // Новое значение duty
                0                    // hpoint
            )
        );
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

extern "C" void app_main()
{
    // xTaskCreate(
    //     pwm_task,      // task function
    //     "pwm_task",    // task name
    //     2048,          // task stack size, bytes
    //     nullptr,       // params passed to function
    //     1,             // task priority
    //     nullptr        // pointer to save task descriptor
    //     // 0           // core number
    // );

    xTaskCreate(
        watch_adc,  
        "watch_adc",     
        4096,       
        nullptr,       
        1,             
        nullptr        
    );
}
