// Adapted from Modos Smooth Graphics by Wenting Zhang (MIT, see LICENSE.msg).
#include "scan.h"
#include "board.h"
#include "codec.h"
#include "driver/gpio.h"
#include "esp_lcd_io_i80.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "esp_rom_gpio.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/gpio_sig_map.h"
#include <stdbool.h>
#include <stdint.h>
#if defined(PAPER_S3) || defined(PAPER_DIY)
enum {
    CE = 13,
    LE = 15,
    CLK = 16,
    SPV = 17,
    CKV = 18,
    ROW_BYTES = 256,
    PCLK = 24000000,
    PREAMBLE = 2,
    FIRST_LATCH = 1,
    BURST = 32
};
#define DATA_PINS {6, 14, 7, 12, 9, 11, 8, 10}
#else
enum {
    CE = 41,
    LE = 42,
    CLK = 4,
    SPV = 45,
    CKV = 48,
    ROW_BYTES = 240,
    PCLK = 26600000,
    PREAMBLE = 3,
    FIRST_LATCH = 0,
    BURST = 16
};
#define DATA_PINS {5, 6, 7, 15, 16, 17, 18, 8}
#endif
static esp_lcd_panel_io_handle_t io;
static const char *scan_error;
const char *scan_fault(void) { return scan_error ? scan_error : board_fault(); }
static volatile bool ready = true;
static Quad table[256];
static DMA_ATTR __attribute__((aligned(64))) uint8_t lines[2][256];
extern const uint8_t clean[] asm("_binary_black_clean_bin_start");
static bool IRAM_ATTR done(esp_lcd_panel_io_handle_t i, esp_lcd_panel_io_event_data_t *e,
                           void *ctx) {
    ready = true;
    return false;
}
bool panel_off(void) {
    bool ok = rails_off();
    gpio_set_level(CKV, 0);
    gpio_set_level(SPV, 0);
    gpio_set_level(LE, 0);
    return ok;
}
static void shutdown_panel(void) { panel_off(); }
void scan_init(void) {
    const gpio_config_t pins = {.mode = GPIO_MODE_OUTPUT,
                                .pin_bit_mask =
                                    (1ULL << CE) | (1ULL << LE) | (1ULL << SPV) | (1ULL << CKV)};
    ESP_ERROR_CHECK(gpio_config(&pins));
#ifdef PAPER_DIY
    // Clear boot-time open-drain settings before i80 claims the data pins.
    gpio_config_t outputs = {.mode = GPIO_MODE_OUTPUT, .pin_bit_mask = 1ULL << CLK};
    const int data[] = DATA_PINS;
    for (unsigned i = 0; i < 8; i++)
        outputs.pin_bit_mask |= 1ULL << data[i];
    ESP_ERROR_CHECK(gpio_config(&outputs));
#endif
    gpio_set_level(CE, 1);
    panel_off();
    ESP_ERROR_CHECK(esp_register_shutdown_handler(shutdown_panel));
    // D/C is unused. Restore LE to normal GPIO before powering the panel.
    esp_lcd_i80_bus_handle_t bus;
    esp_lcd_i80_bus_config_t b = {.dc_gpio_num = LE,
                                  .wr_gpio_num = CLK,
                                  .clk_src = LCD_CLK_SRC_PLL160M,
                                  .data_gpio_nums = DATA_PINS,
                                  .bus_width = 8,
                                  .max_transfer_bytes = 256,
                                  .dma_burst_size = BURST};
    ESP_ERROR_CHECK(esp_lcd_new_i80_bus(&b, &bus));
    esp_lcd_panel_io_i80_config_t c = {.cs_gpio_num = CE,
                                       .pclk_hz = PCLK,
                                       .trans_queue_depth = 2,
                                       .on_color_trans_done = done,
                                       .lcd_cmd_bits = 8,
                                       .lcd_param_bits = 8,
                                       .dc_levels = {.dc_data_level = 1}};
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i80(bus, &c, &io));
    esp_rom_gpio_connect_out_signal(LE, SIG_GPIO_OUT_IDX, false, false);
    gpio_set_direction(LE, GPIO_MODE_OUTPUT);
    gpio_set_level(LE, 0);
    for (int i = 0; i < 256; i++)
        table[i] = expand4(i & 15, i >> 4);
}
static inline bool wait_dma(void) {
    int64_t start = esp_timer_get_time();
#ifdef PAPER_DIY
    const int timeout_us = 100000; // Allow completion during network preemption.
#else
    const int timeout_us = 10000;
#endif
    while (!ready)
        if (esp_timer_get_time() - start > timeout_us && !ready) {
            scan_error = "dma_timeout";
            return false;
        }
    return true;
}
static bool IRAM_ATTR send_line(uint8_t *p, bool first) {
    if (!wait_dma())
        return false;
    if (FIRST_LATCH || !first) {
        gpio_set_level(CKV, 0);
        gpio_set_level(LE, 1);
        gpio_set_level(LE, 0);
    }
    gpio_set_level(CKV, 1);
    ready = false;
    if (esp_lcd_panel_io_tx_color(io, -1, p, ROW_BYTES) != ESP_OK) {
        scan_error = "dma_submit";
        return false;
    }
    return true;
}
static bool field(const Motion *s, uint8_t solid) {
    gpio_set_level(CKV, 1);
    esp_rom_delay_us(7);
    gpio_set_level(SPV, 0);
    esp_rom_delay_us(10);
    gpio_set_level(CKV, 0);
    gpio_set_level(CKV, 1);
    esp_rom_delay_us(8);
    gpio_set_level(SPV, 1);
    esp_rom_delay_us(10);
    gpio_set_level(CKV, 0);
    for (int j = 0; j < PREAMBLE; j++) {
        gpio_set_level(CKV, 1);
        if (PREAMBLE == 3)
            esp_rom_delay_us(18);
        gpio_set_level(CKV, 0);
    }
    for (unsigned y = 0; y < HEIGHT; y++) {
        uint8_t *p = lines[y & 1];
        if (s)
            expand_line(p, s, table, y);
        else
            memset(p, solid, WIDTH * 3 / 4);
        for (unsigned j = 0; j < 3; j++)
            if (!send_line(p, y == 0 && j == 0))
                return false;
    }
    memset(lines[0], 0, 256);
    return send_line(lines[0], false) && wait_dma();
}
bool scan_video(Motion *s) {
    advance_field(s);
    return field(s, 0);
}
static unsigned black_scans;
unsigned boot_black_scans(void) { return black_scans; }
bool panel_clear(ClearTarget target) {
    gpio_set_level(SPV, 1);
    gpio_set_level(CKV, 1);
    if (!rails_on())
        return false;
#ifdef PAPER_DIY
    if (target != CLEAR_BLACK) {
        scan_error = "clear_target";
        return false;
    }
    // Match M5GFX fast black. Count complete fields even under preemption.
    vTaskDelay(pdMS_TO_TICKS(10));
    for (unsigned i = 0; i < 8; ++i) {
        if (!field(NULL, i < 2 ? 0xaa : 0x55))
            return false;
        vTaskDelay(1);
    }
    black_scans = 6;
#else
    // Map black_clean's W->B and B->W pulse times to the slower i80 scan.
    // A 24 MHz epdiy sweep takes about 6.5 ms. Limit each direction to
    // eight i80 sweeps as in MSG's full-image path. Never drive on a timeout.
    for (unsigned pass = 0; pass <= (unsigned)target; pass++) {
        unsigned pulses = 0;
        for (int k = 0; k < 38; k++) {
            unsigned op = pass ? (clean[k * 64 + 60] >> 6) : (clean[k * 64 + 3] & 3);
            if (op == (pass ? 2 : 1))
                pulses++;
        }
        if (pulses != 17) {
            scan_error = "waveform";
            return false;
        }
        unsigned elapsed = 0;
        for (int j = 0; j < 8 && elapsed < pulses * 6500; j++) {
            int64_t start = esp_timer_get_time();
            if (!field(NULL, pass ? 0xaa : 0x55))
                return false;
            if (target == CLEAR_BLACK)
                black_scans++;
            elapsed += esp_timer_get_time() - start;
            vTaskDelay(1);
        }
    }
#endif
    return field(NULL, 0);
}
