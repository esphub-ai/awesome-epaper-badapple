#include "../projects/epaper-badapple/ui.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <zlib.h>
bool inflate_frame(uint8_t *out, const uint8_t *in, unsigned n) {
    uLongf size = PIXELS;
    return uncompress(out, &size, in, n) == Z_OK && size == PIXELS;
}
int main(int argc, char **argv) {
    assert(argc == 3);
    FILE *fp = fopen(argv[1], "rb"), *raw = fopen(argv[2], "wb");
    assert(fp && raw);
    uint8_t buf[MAXPACK], work[PIXELS], expected[PIXELS];
    unsigned fps, count;
    Keys k = {.stable = 1, .raw = 1};
    assert(debounce(&k, 1, 90000) == NONE);
    assert(debounce(&k, 0, 100000) == NONE);
    assert(debounce(&k, 0, 130000) == NONE);
    assert(debounce(&k, 1, 140000) == NONE);
    assert(debounce(&k, 0, 145000) == NONE);
    assert(debounce(&k, 1, 152000) == NONE);
    assert(debounce(&k, 1, 177000) == TOGGLE);
    assert(debounce(&k, 1, 1200000) == NONE);
    assert(debounce(&k, 2, 1250000) == NONE);
    assert(debounce(&k, 2, 1300000) == REPLAY);
    Meter meter = {.since = -1, .fps = -1};
    for (int n = 0; n <= 30; n++)
        record_frame(&meter, n * 1000000LL / 30);
    assert(meter.fps == 30);
    for (int n = 1; n <= 24; n++)
        record_frame(&meter, 1000000 + n * 1000000LL / 24);
    assert(meter.fps == 24);
    puts("held key, debounce, toggle, replay and 30/24 fps windows OK");
    Motion m = {0};
    assert(fread(buf, 1, 12, fp) == 12 && header(buf, &fps, &count));
    uint8_t display[PIXELS];
    for (unsigned i = 0; i < count; i++) {
        assert(fread(buf, 1, 2, fp) == 2);
        unsigned n = buf[0] + buf[1] * 256;
        assert(n <= MAXPACK && fread(buf, 1, n, fp) == n && unpack(m.plane, work, buf, n));
        assert(fwrite(m.plane, 1, PIXELS, raw) == PIXELS);
        memcpy(expected, m.plane, PIXELS);
        overlay(display, m.plane, (int)(i % 32) - 1);
        assert(!memcmp(m.plane, expected, PIXELS));
        unsigned diff = 0;
        for (unsigned j = 0; j < PIXELS; j++) {
            if (display[j] != expected[j]) {
                assert(j % STRIDE < 5 && j / STRIDE >= 5 && j / STRIDE < 12);
                ++diff;
            }
        }
        assert(diff);
    }
    assert(fgetc(fp) == EOF);
    printf("%u frames at %u fps decoded\n", count, fps);
    fclose(fp);
    assert(fclose(raw) == 0);
    memset(buf, 0, 12);
    assert(!header(buf, &fps, &count));
    assert(!unpack(m.plane, work, buf, MAXPACK + 1));
    assert(!unpack(m.plane, work, buf, 4));
    memset(&m, 0, sizeof m);
    Quad table[256];
    for (unsigned i = 0; i < 256; i++)
        table[i] = expand4(i & 15, i >> 4);
    // First frame from a solid black panel must only drive changed pixels white.
    memset(&m, 0xff, sizeof m);
    reset_history(&m, true);
    for (unsigned i = 0; i < PIXELS; ++i)
        m.plane[i] = (uint8_t)i;
    for (int pass = 0; pass < 5; pass++) {
        advance_field(&m);
        for (int row = 0; row < HEIGHT; row++) {
            uint8_t data[240];
            expand_line(data, &m, table, row);
            for (int x = 0; x < 960; x++) {
                int p = row * WIDTH + x / 3;
                bool black = m.plane[p / 8] & (128 >> (p % 8));
                unsigned op = (data[x / 4] >> (6 - 2 * (x % 4))) & 3;
                assert(op == ((pass < 4 && !black) ? 2 : 0));
            }
        }
    }
    reset_history(&m, false);
    advance_field(&m);
    assert(memcmp(m.changes[0], m.plane, PIXELS) == 0);
    puts("black-to-video transition, pulse expiry and white resume OK");
    memset(&m, 0, sizeof m);
    uint8_t history[5][PIXELS] = {0}, line[240];
    for (int field = 0; field < 24; field++) {
        if (field < 12)
            for (unsigned i = 0; i < PIXELS; i++)
                m.plane[i] = rand() & 255;
        memcpy(history[field % 5], m.plane, PIXELS);
        advance_field(&m);
        for (int y = 0; y < 180; y++) {
            expand_line(line, &m, table, y);
            for (int x = 0; x < 960; x++) {
                int pixel = y * 320 + x / 3, idx = pixel / 8, mask = 128 >> (pixel % 8);
                int changed = 0;
                for (int j = 0; j < 5; j++)
                    changed |= (history[j][idx] ^ m.plane[idx]) & mask;
                unsigned v = changed ? ((m.plane[idx] & mask) ? 1 : 2) : 0;
                assert(((line[x / 4] >> (6 - 2 * (x % 4))) & 3) == v);
            }
        }
    }
    puts("bad input, 3x horizontal mapping, four-field persistence, fast reversals and idle drive "
         "OK");
}
