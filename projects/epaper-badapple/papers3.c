// PaperS3 panel power and GT911 touch. Keep GPIO44 low for battery operation.
#include "board.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_rom_sys.h"

enum { EN = 45, BOOST = 46 };
static i2c_master_dev_handle_t touch;
static bool down;

const char *board_fault(void) { return "papers3"; }
unsigned board_status(void) { return down; }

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
bool board_init(void) {
    const gpio_config_t pins = {.mode = GPIO_MODE_OUTPUT,
                                .pin_bit_mask = (1ULL << EN) | (1ULL << BOOST)};
    if (gpio_config(&pins) != ESP_OK || !rails_off())
        return false;
    const i2c_master_bus_config_t cfg = {.i2c_port = 1,
                                         .sda_io_num = 41,
                                         .scl_io_num = 42,
                                         .clk_source = I2C_CLK_SRC_DEFAULT,
                                         .glitch_ignore_cnt = 7,
                                         .flags.enable_internal_pullup = 1};
    i2c_master_bus_handle_t bus;
    if (i2c_new_master_bus(&cfg, &bus) != ESP_OK)
        return false;
    const uint8_t addrs[] = {0x5d, 0x14};
    for (unsigned i = 0; i < sizeof addrs; i++) {
        if (i2c_master_probe(bus, addrs[i], 30) != ESP_OK)
            continue;
        const i2c_device_config_t dev = {.device_address = addrs[i], .scl_speed_hz = 400000};
        if (i2c_master_bus_add_device(bus, &dev, &touch) == ESP_OK)
            break;
    }
    // Remote playback commands remain available without a touch controller.
    return true;
}
bool board_keys(unsigned *mask) {
    uint8_t reg[] = {0x81, 0x4e, 0}, status;
    if (touch && i2c_master_transmit_receive(touch, reg, 2, &status, 1, 15) == ESP_OK &&
        (status & 0x80) && i2c_master_transmit(touch, reg, 3, 15) == ESP_OK)
        down = (status & 15) > 0;
    *mask = down;
    return true;
}
