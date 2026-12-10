#include "ssd1306.h"
#include <cstring>
#include <cstdlib>
#include "font_5x7.h"

void SSD1306::draw_line(
    int x0, int y0,
    int x1, int y1,
    bool state
)
{
    int dx = std::abs(x1 - x0);
    int dy = -std::abs(y1 - y0);

    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;

    int err = dx + dy;

    while (true)
    {
        set_pixel(x0, y0, state);

        if (x0 == x1 && y0 == y1)
            break;

        int e2 = 2 * err;

        if (e2 >= dy)
        {
            err += dy;
            x0 += sx;
        }

        if (e2 <= dx)
        {
            err += dx;
            y0 += sy;
        }
    }
}

void SSD1306::draw_char(int x, int y, char c, int scale)
{
    if (scale < 1)
        return;

    if (c < ' ' || c > 'Z')
        c = '?';

    const uint8_t* glyph = FONT_5X7[c - ' '];

    for (int col = 0; col < 5; col++)
    {
        for (int row = 0; row < 7; row++)
        {
            bool state = (glyph[col] >> row) & 1;

            for (int dx = 0; dx < scale; dx++)
            {
                for (int dy = 0; dy < scale; dy++)
                {
                    set_pixel(
                        x + col * scale + dx,
                        y + row * scale + dy,
                        state
                    );
                }
            }
        }
    }
}

void SSD1306::draw_string(
    int x,
    int y,
    const char* str,
    int scale
)
{
    if (str == nullptr || scale < 1)
        return;

    while (*str != '\0')
    {
        draw_char(x, y, *str, scale);

        x += 6 * scale;
        str++;
    }
}

esp_err_t SSD1306::init(
    i2c_master_bus_handle_t bus_handle,
    uint8_t address
)
{
    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = address;
    dev_cfg.scl_speed_hz = 100000;

    esp_err_t err = i2c_master_bus_add_device(
        bus_handle,
        &dev_cfg,
        &display_handle
    );

    if (err != ESP_OK)
        return err;

    const uint8_t commands[] = {
        0x00,        // Control byte
        0xAE,        // Display OFF
        0xD5, 0x80,
        0xA8, 0x3F,
        0xD3, 0x00,
        0x40,
        0x8D, 0x14,
        0x20, 0x00,  // Horizontal addressing
        0xA1,
        0xC8,
        0xDA, 0x12,
        0x81, 0x7F,
        0xD9, 0xF1,
        0xDB, 0x20,
        0x2E,
        0xA4,        // Display framebuffer
        0xA6,
        0xAF         // Display ON
    };

    return i2c_master_transmit(
        display_handle,
        commands,
        sizeof(commands),
        100
    );
}

void SSD1306::set_pixel(int x, int y, bool state)
{
    if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT)
        return;

    int page = y / 8;
    int index = page * WIDTH + x;
    int bit = y % 8;

    if (state)
        framebuffer[index] |= (1 << bit);
    else
        framebuffer[index] &= ~(1 << bit);
}

void SSD1306::clear()
{
    memset(framebuffer, 0, sizeof(framebuffer));
}

esp_err_t SSD1306::update()
{
    const uint8_t commands[] = {
        0x00,          // Control byte
        0x21, 0, 127,  // Column range
        0x22, 0, 7     // Page range
    };

    esp_err_t err = i2c_master_transmit(
        display_handle,
        commands,
        sizeof(commands),
        100
    );

    if (err != ESP_OK)
        return err;

    uint8_t data[BUFFER_SIZE + 1];

    data[0] = 0x40;

    memcpy(data + 1, framebuffer, BUFFER_SIZE);

    return i2c_master_transmit(
        display_handle,
        data,
        sizeof(data),
        200
    );
}