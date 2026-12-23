// Common to the PaperS3 and PaperDIY board drivers.
#pragma once
#include "driver/gpio.h"
#include "esp_rom_sys.h"

enum { EN = 45, BOOST = 46 };
bool rails_off(void) {
    gpio_set_level(BOOST, 0);
    esp_rom_delay_us(100);
    return gpio_set_level(EN, 0) == ESP_OK;
}
bool rails_on(void) {
    if (gpio_set_level(EN, 1) != ESP_OK)
        return false;
    esp_rom_delay_us(100);
    if (gpio_set_level(BOOST, 1) != ESP_OK)
        return false;
    esp_rom_delay_us(100);
    return true;
}
static bool init_rails(void) {
    const gpio_config_t pins = {.mode = GPIO_MODE_OUTPUT,
                                .pin_bit_mask = (1ULL << EN) | (1ULL << BOOST)};
    return gpio_config(&pins) == ESP_OK && rails_off();
}
