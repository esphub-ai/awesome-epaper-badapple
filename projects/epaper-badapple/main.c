#include "board.h"
#include "cJSON.h"
#include "codec.h"
#include "driver/gpio.h"
#include "eh_agent.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "ui.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "miniz.h"
#include "scan.h"

#include <stdio.h>
#include <stdlib.h>

extern const uint8_t embedded[] asm("_binary_movie_pmv_start");
extern const uint8_t movie_end[] asm("_binary_movie_pmv_end");
static Keys keys;
static const char *stage;
static unsigned decoded, fields;
static Motion *motion;
static uint8_t *work, *packet;
static const uint8_t *movie, *end, *pos;
static uint8_t *picture;
static bool read_bytes(uint8_t *out, size_t n) {

    if ((size_t)(end - pos) < n)
        return false;
    memcpy(out, pos, n);
    pos += n;
    return true;
}
bool inflate_frame(uint8_t *out, const uint8_t *in, unsigned n) {
    return tinfl_decompress_mem_to_mem(out, PIXELS, in, n, TINFL_FLAG_PARSE_ZLIB_HEADER) == PIXELS;
}
static bool decode(void) {
    uint8_t hdr[2];
    if (!read_bytes(hdr, 2))
        return false;
    unsigned n = hdr[0] + 256u * hdr[1];
    if (n > MAXPACK || !read_bytes(packet, n) || !unpack(picture, work, packet, n))
        return false;
    ++decoded;
    return true;
}
static Action controls(void) {
    unsigned sample;
    if (!board_keys(&sample))
        return FAULT;
    Action press = debounce(&keys, sample, esp_timer_get_time());
    if (press != NONE)
        return press;
    char *message = eh_message_receive();
    if (message) {
        cJSON *obj = cJSON_Parse(message);
        free(message);
        const cJSON *payload = cJSON_GetObjectItemCaseSensitive(obj, "payload");
        const char *action =
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "action"));
        bool toggle = action && strcmp(action, "toggle") == 0;

        bool restart = action && !strcmp(action, "replay");
        cJSON_Delete(obj);
        if (restart)
            return REPLAY;
        if (toggle)
            return TOGGLE;
    }
    return NONE;
}
static Action wait_action(void) {
    Action a;
    do {
        vTaskDelay(pdMS_TO_TICKS(25));
        a = controls();
    } while (a == NONE);
    return a;
}
static void report(unsigned frames, unsigned dropped, unsigned scans, int64_t elapsed) {
    char buf[160];
    snprintf(buf, sizeof buf,
             "{\"frames\":%u,\"skipped\":%u,\"scans\":%u,\"ms\":%lld,"
             "\"boot_black_scans\":%u}",
             frames, dropped, scans, (long long)(elapsed / 1000), boot_black_scans());
    ESP_LOGI("motion", "%s", buf);
    eh_event("motion.progress", buf);
}
#ifdef PAPER_DIY
enum { HOLD_MS = 500 };
#define REST_COLOR CLEAR_BLACK
#else
enum { HOLD_MS = 300 };
#define REST_COLOR CLEAR_WHITE
#endif
static Action play(bool boot) {
    uint8_t hdr[12];
    memset(picture, 0, PIXELS);
    decoded = fields = 0;
    stage = "header";
    pos = movie;
    unsigned fps, count;
    if (!read_bytes(hdr, sizeof hdr) || !header(hdr, &fps, &count))
        return FAULT;
    stage = "clear";
    const ClearTarget background = boot ? CLEAR_BLACK : REST_COLOR;
    if (!panel_clear(background))
        return FAULT;
    // The last scan was neutral. Hold black without applying extra drive pulses.
    if (background == CLEAR_BLACK) {
        char msg[64];
        snprintf(msg, sizeof msg, "{\"hold_ms\":%d,\"power_good\":true}", HOLD_MS);
        eh_event("motion.black", msg);
        vTaskDelay(pdMS_TO_TICKS(HOLD_MS));
    }
    stage = "decode";
    reset_history(motion, background == CLEAR_BLACK);
    if (!decode())
        return FAULT;
    Meter meter = {.since = -1, .fps = -1};
    unsigned previous = 0;
    unsigned frames = 1, dropped = 0, scans = 0, tail = 0;
    int64_t start = esp_timer_get_time(), next_report = 2000000;
    while (true) {
        int64_t tick = esp_timer_get_time();
        unsigned target = (tick - start) * fps / 1000000;
        if (target >= count)
            target = count - 1;
        // Decode dependencies even when the display misses a deadline.
        if (target >= frames) {
            dropped += target - frames;
            stage = "decode";
            while (frames <= target) {
                if (!decode())
                    return FAULT;
                ++frames;
            }
        }
        if (frames != previous)
            overlay(motion->plane, picture, meter.fps);
        stage = "scan";
        if (!scan_video(motion))
            return FAULT;
        if (frames != previous) {
            record_frame(&meter, esp_timer_get_time() - start);
            previous = frames;
        }
        scans++;
        fields = scans;
        if (frames == count && ++tail >= 4 && (tick - start) * fps >= count * 1000000LL)
            break;
        if (tick - start >= next_report) {
            report(frames, dropped, scans, tick - start);
            next_report += 5000000;
        }
        stage = "input";
        Action command = controls();
        if (command == FAULT || command == REPLAY)
            return command;
        if (command == TOGGLE) {
            int64_t pause = esp_timer_get_time();
            if (!panel_off())
                return FAULT;
            command = wait_action();
            if (command != TOGGLE)
                return command;
            if (!panel_clear(REST_COLOR))
                return FAULT;
            reset_history(motion, REST_COLOR == CLEAR_BLACK);
            start += esp_timer_get_time() - pause;
            continue;
        }
        // Give idle and networking tasks time, and cap drive rate at 60 fields/s.
        int64_t remaining = 16667 - (esp_timer_get_time() - tick);
        vTaskDelay(remaining > 1000 ? remaining / 1000 : 1);
    }
    report(frames, dropped, scans, esp_timer_get_time() - start);
    if (!panel_clear(REST_COLOR))
        return FAULT;
    // Draw the replay glyph with the opposite polarity to the cleared panel.
    reset_history(motion, REST_COLOR == CLEAR_BLACK);
    memset(motion->plane, REST_COLOR == CLEAR_BLACK ? 0xff : 0, PIXELS);
    for (int y = -22; y <= 22; y++)
        for (int x = -22; x <= 22; x++) {
            int r = x * x + y * y;
            if ((r >= 19 * 19 && r <= 21 * 21) ||
                (x >= -6 && x <= 10 && abs(y) * 16 <= (10 - x) * 10)) {
                unsigned i = (y + 90) * WIDTH + x + 160;
                motion->plane[i / 8] ^= 128 >> (i % 8);
            }
        }
    for (int i = 0; i < 5; i++) {
        stage = "scan";
        if (!scan_video(motion))
            return FAULT;
        vTaskDelay(1);
    }
    return NONE;
}
static void player(void *arg) {
    unsigned sample;
    if (!board_init() || !board_keys(&sample)) {
        ESP_LOGE("motion", "Board initialization failed");
        eh_event("motion.error", "{\"stage\":\"board\"}");
        vTaskDelete(NULL);
        return;
    }
    keys = (Keys){.raw = sample, .stable = sample};
    size_t bytes = 0;
    movie = card_movie(&bytes);
    if (!movie) {
        movie = embedded;
        bytes = movie_end - embedded;
    }
    end = movie + bytes;
    eh_event("motion.source", movie == embedded ? "{\"card\":false}" : "{\"card\":true}");
    scan_init();
    bool boot = true;
    for (;;) {
        Action result = play(boot);
        boot = false;
        if (!panel_off() || result == FAULT)
            break;
        if (result == REPLAY)
            continue;
        eh_event("motion.complete", "{}");
        if (wait_action() == FAULT)
            break;
    }
    ESP_LOGE("motion", "playback stopped");
    char detail[192];
    snprintf(
        detail, sizeof detail,
        "{\"stage\":\"%s\",\"fault\":\"%s\",\"status\":%u,\"frames\":%u,\"scans\":%u,\"black\":%u}",
        stage, scan_fault(), board_status(), decoded, fields, boot_black_scans());
    eh_event("motion.error", detail);
    vTaskDelete(NULL);
}
void app_main(void) {
#ifdef PAPER_S3
    gpio_set_level(44, 0);
    gpio_set_direction(44, GPIO_MODE_OUTPUT);
#endif
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    motion = heap_caps_malloc(sizeof *motion, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    work = heap_caps_malloc(PIXELS, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    packet = heap_caps_malloc(MAXPACK, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    picture = heap_caps_malloc(PIXELS, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    if (!picture || !motion || !work || !packet ||
        xTaskCreatePinnedToCore(player, "video", 20480, NULL, 4, NULL, 1) != pdPASS)
        ESP_LOGE("motion", "Insufficient memory for video");
}
