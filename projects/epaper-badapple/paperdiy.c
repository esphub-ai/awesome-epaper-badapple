// M5Stack PaperDIY K159. M5GFX 02107b8 and M5Unified 2fe93c0.
#include "board.h"
#include "driver/i2c_master.h"
#include "m5_rails.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum { A = GPIO_NUM_4, B = GPIO_NUM_3, PMIC = 0x6e };
static i2c_master_dev_handle_t pmic;

static bool read_pm(uint8_t reg, uint8_t *data, size_t count) {
    return i2c_master_transmit_receive(pmic, &reg, 1, data, count, 30) == ESP_OK;
}
static bool write_pm(uint8_t reg, uint8_t value) {
    uint8_t data[] = {reg, value};
    return i2c_master_transmit(pmic, data, sizeof data, 30) == ESP_OK;
}
static bool set_pm(uint8_t reg, uint8_t mask, uint8_t value) {
    uint8_t before, after;
    return read_pm(reg, &before, 1) && write_pm(reg, (before & ~mask) | value) &&
           read_pm(reg, &after, 1) && (after & mask) == value;
}

const char *board_fault(void) { return "paperdiy"; }
unsigned board_status(void) { return (!gpio_get_level(A)) | (!gpio_get_level(B) << 1); }

bool board_init(void) {
    if (!init_rails())
        return false;
    gpio_config_t keys = {.mode = GPIO_MODE_INPUT,
                          .pin_bit_mask = (1ULL << A) | (1ULL << B),
                          .pull_up_en = GPIO_PULLUP_ENABLE};
    if (gpio_config(&keys) != ESP_OK)
        return false;
    i2c_master_bus_config_t config = {.i2c_port = I2C_NUM_1,
                                      .sda_io_num = 41,
                                      .scl_io_num = 42,
                                      .clk_source = I2C_CLK_SRC_DEFAULT,
                                      .glitch_ignore_cnt = 7,
                                      .flags.enable_internal_pullup = 1};
    i2c_master_bus_handle_t bus;
    if (i2c_new_master_bus(&config, &bus) != ESP_OK)
        return false;
    i2c_device_config_t device = {.device_address = PMIC, .scl_speed_hz = 100000};
    if (i2c_master_bus_add_device(bus, &device, &pmic) != ESP_OK)
        return false;
    // M5PM1 can be asleep on the first address cycle. Match M5GFX's 200 ms wake window.
    uint8_t id[2];
    int64_t until = esp_timer_get_time() + 200000;
    while (!read_pm(0, id, 2)) {
        if (esp_timer_get_time() >= until)
            return false;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (id[0] != 0x50 || id[1] != 0x20)
        return false;
    // Configure only the EPD_PWR output (GPIO2) using the board's power-up sequence.
    if (!write_pm(0x09, 0) || !write_pm(0x0a, 0) || !set_pm(0x16, 0x30, 0) || !set_pm(0x10, 4, 4) ||
        !set_pm(0x13, 4, 0) || !set_pm(0x11, 4, 4))
        return false;
    vTaskDelay(pdMS_TO_TICKS(10));
    return true;
}
bool board_keys(unsigned *mask) {
    *mask = board_status();
    return true;
}
