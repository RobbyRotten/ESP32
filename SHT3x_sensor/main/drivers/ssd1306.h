#pragma once

#include <cstdint>
#include "driver/i2c_master.h"

class SSD1306
{
public:
    static constexpr int WIDTH = 128;
    static constexpr int HEIGHT = 64;
    static constexpr int BUFFER_SIZE = WIDTH * HEIGHT / 8;

    esp_err_t init(
        i2c_master_bus_handle_t bus_handle,
        uint8_t address = 0x3C
    );

    void draw_line(
        int x0, int y0,
        int x1, int y1,
        bool state = true
    );
    void clear();
    void set_pixel(int x, int y, bool state = true);
    void draw_char(int x, int y, char c, int scale = 1);
    void draw_string(
        int x,
        int y,
        const char* str,
        int scale = 1
    );
    void draw_rect(int x, int y, int width, int height);
    esp_err_t update();

private:
    i2c_master_dev_handle_t display_handle = nullptr;

    uint8_t framebuffer[BUFFER_SIZE] = {};
};
