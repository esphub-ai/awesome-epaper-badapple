// Read the optional clip before enabling the EPD. Never write to or format the card.
#include "board.h"
#include "codec.h"
#include "driver/gpio.h"
#include "driver/sdspi_host.h"
#include "esp_heap_caps.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include <stdio.h>
#include <stdlib.h>
#if defined(PAPER_S3) || defined(PAPER_DIY)
enum { MOSI = 38, MISO = 40, SCLK = 39, CS = 47 };
#else
enum { MOSI = 13, MISO = 21, SCLK = 14, CS = 12 };
#endif

static uint8_t *load(FILE *fp, size_t *length) {
    uint8_t hdr[12];
    unsigned fps, count;
    if (fread(hdr, 1, sizeof hdr, fp) != sizeof hdr || !header(hdr, &fps, &count) ||
        fseek(fp, 0, SEEK_END) != 0)
        return NULL;
    long n = ftell(fp);
    if (n < 12L + 2L * count || n > 4L * 1024 * 1024 || fseek(fp, 0, SEEK_SET) != 0)
        return NULL;
    uint8_t *data = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!data)
        return NULL;
    if (fread(data, 1, n, fp) != (size_t)n) {
        free(data);
        return NULL;
    }
    *length = n;
    return data;
}
const uint8_t *card_movie(size_t *length) {
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;
    spi_bus_config_t bus = {.mosi_io_num = MOSI,
                            .miso_io_num = MISO,
                            .sclk_io_num = SCLK,
                            .quadwp_io_num = -1,
                            .quadhd_io_num = -1,
                            .max_transfer_sz = 4000};
    sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
    dev.host_id = host.slot;
    dev.gpio_cs = CS;
    gpio_set_pull_mode(MISO, GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(CS, GPIO_PULLUP_ONLY);
    if (spi_bus_initialize(host.slot, &bus, SDSPI_DEFAULT_DMA) != ESP_OK)
        return NULL;
    esp_vfs_fat_mount_config_t mount = {.max_files = 2, .format_if_mount_failed = false};
    sdmmc_card_t *card;
    uint8_t *data = NULL;
    if (esp_vfs_fat_sdspi_mount("/sd", &host, &dev, &mount, &card) == ESP_OK) {
        FILE *fp = fopen("/sd/badapple.pmv", "rb");
        if (fp) {
            data = load(fp, length);
            fclose(fp);
        }
        esp_vfs_fat_sdcard_unmount("/sd", card);
    }
    spi_bus_free(host.slot);
    return data;
}
