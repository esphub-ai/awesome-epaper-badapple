// LilyGO T5S3 Pro Lite, H752-01. The high voltage controls are on PCA9535 port 1.
#include "board.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum {
    PCA_IN = 1,
    PCA_OUT = 3,
    PCA_POL = 5,
    PCA_CONFIG = 7,
    OE = 1,
    MODE = 2,
    BUTTON = 4,
    PWRUP = 8,
    VCOM = 16,
    WAKE = 32,
    GOOD = 64,
    IRQ = 128,
    TPS_ENABLE = 1,
    TPS_VCOM = 3,
    TPS_STATUS = 15
};
static i2c_master_dev_handle_t pca, tps;
static bool active;
static const char *failure;
static uint8_t status_value;
const char *board_fault(void) { return failure ? failure : "unknown"; }
unsigned board_status(void) { return status_value; }
static bool read_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *val) {
    return i2c_master_transmit_receive(dev, &reg, 1, val, 1, 20) == ESP_OK;
}
static bool write_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val) {
    const uint8_t buf[] = {reg, val};
    return i2c_master_transmit(dev, buf, sizeof buf, 20) == ESP_OK;
}
static bool check_good(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t mask) {
    int64_t until = esp_timer_get_time() + 400000;
    do {
        uint8_t value;
        if (!read_reg(dev, reg, &value))
            return false;
        status_value = value;
        if ((value & mask) == mask)
            return true;
        vTaskDelay(pdMS_TO_TICKS(2));
    } while (esp_timer_get_time() < until);
    return false;
}
bool rails_off(void) {
    if (!active)
        return true;
    bool down = write_reg(pca, PCA_OUT, WAKE);
    vTaskDelay(pdMS_TO_TICKS(2));
    bool off = write_reg(pca, PCA_OUT, 0);
    active = !off;
    if (!down || !off)
        ESP_LOGE("t5", "panel shutdown not confirmed");
    return down && off;
}
bool rails_on(void) {
    if (active)
        return true;
    // RAM VCOM, -1.56 V as in the factory application. Never program the EEPROM.
    active = true;
    failure = "wake";
    if (!write_reg(pca, PCA_OUT, WAKE | OE))
        goto fail;
    vTaskDelay(pdMS_TO_TICKS(5));
    failure = "power_up";
    if (!write_reg(pca, PCA_OUT, WAKE | OE | PWRUP) ||
        !write_reg(pca, PCA_OUT, WAKE | OE | PWRUP | VCOM))
        goto fail;
    vTaskDelay(pdMS_TO_TICKS(2));
    failure = "pca_good";
    if (!check_good(pca, PCA_IN, GOOD))
        goto fail;
    failure = "tps_enable";
    if (!write_reg(tps, TPS_ENABLE, 0x3f))
        goto fail;
    failure = "vcom";
    if (!write_reg(tps, TPS_VCOM + 1, 0) || !write_reg(tps, TPS_VCOM, 156))
        goto fail;
    failure = "tps_good";
    if (!check_good(tps, TPS_STATUS, 0xfa))
        goto fail;
    failure = "mode";
    if (!write_reg(pca, PCA_OUT, WAKE | OE | PWRUP | VCOM | MODE))
        goto fail;
    failure = NULL;
    ESP_LOGI("t5", "PCA and TPS power good, VCOM -1560 mV");
    return true;
fail:
    rails_off();
    ESP_LOGE("t5", "panel failure %s", failure);
    return false;
}
bool board_keys(unsigned *mask) {
    uint8_t sample;
    if (!read_reg(pca, PCA_IN, &sample)) {
        failure = "button_bus";
        return false;
    }
    if (active && !(sample & GOOD)) {
        failure = "lost_power";
        status_value = sample;
        return false;
    }
    *mask = (!gpio_get_level(GPIO_NUM_0)) | ((sample & BUTTON) ? 0 : 2);
    return true;
}
bool board_init(void) {
    const gpio_config_t key = {
        .pin_bit_mask = 1ULL, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    const i2c_master_bus_config_t cfg = {.i2c_port = I2C_NUM_0,
                                         .sda_io_num = 39,
                                         .scl_io_num = 40,
                                         .clk_source = I2C_CLK_SRC_DEFAULT,
                                         .glitch_ignore_cnt = 7,
                                         .flags.enable_internal_pullup = true};
    i2c_master_bus_handle_t bus;
    i2c_device_config_t expander = {.device_address = 0x20, .scl_speed_hz = 100000};
    i2c_device_config_t supply = {.device_address = 0x68, .scl_speed_hz = 100000};
    if (gpio_config(&key) != ESP_OK || gpio_set_level(11, 0) != ESP_OK ||
        gpio_set_direction(11, GPIO_MODE_OUTPUT) != ESP_OK ||
        i2c_new_master_bus(&cfg, &bus) != ESP_OK ||
        i2c_master_bus_add_device(bus, &expander, &pca) != ESP_OK ||
        i2c_master_bus_add_device(bus, &supply, &tps) != ESP_OK)
        return false;
    uint8_t cfg_read;
    return write_reg(pca, PCA_OUT, 0) && write_reg(pca, PCA_POL, 0) &&
           write_reg(pca, PCA_CONFIG, IRQ | GOOD | BUTTON) &&
           read_reg(pca, PCA_CONFIG, &cfg_read) && cfg_read == (IRQ | GOOD | BUTTON);
}
