#include "../projects/epaper-badapple/ui.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    Quad lut[256];
    for (unsigned i = 0; i < 256; i++)
        lut[i] = expand4(i & 15, i >> 4);
    Motion m = {0};
    uint8_t frame[PIXELS], line[240];
    // A full-width clip must keep all content outside the larger readout.
    memset(frame, 0x33, PIXELS);
    overlay(m.plane, frame, 30);
    for (unsigned i = 0; i < PIXELS; ++i) {
        assert(frame[i] == 0x33);
        if (i / STRIDE >= HUD_ROWS || i % STRIDE >= GUTTER_BYTES)
            assert(m.plane[i] == frame[i]);
    }
    memset(frame, 255, PIXELS);
    reset_history(&m, true);
    overlay(m.plane, frame, 30);
    unsigned white = 0;
    static uint8_t hits[HEIGHT][960];
    for (unsigned f = 0; f < EDGE_START + EDGE_PERIOD; ++f) {
        advance_field(&m);
        for (unsigned y = 0; y < HEIGHT; y++) {
            expand_line(line, &m, lut, y);
            for (unsigned x = 0; x < 960; x++) {
                unsigned op = (line[x / 4] >> (6 - 2 * (x % 4))) & 3;
                bool side = x < 120 || x >= 840;
                unsigned i = y * WIDTH + x / 3;
                bool ink = m.plane[i / 8] & (128 >> (i % 8));
                if (!ink) {
                    assert(x < 120 && y < HUD_ROWS);
                    ++white;
                }
                if (f < EDGE_START)
                    assert(op == (!ink && f < 6 ? 2u : (side && f < 2 ? 1u : 0u)));
                else if (op) {
                    assert(side && op == (ink ? 1u : 2u));
                    hits[y][x]++;
                }
            }
        }
    }
    assert(white);
    for (unsigned y = 0; y < HEIGHT; ++y)
        for (unsigned x = 0; x < 960; ++x)
            assert(hits[y][x] == (x < 120 || x >= 840));
    // Enforce the hard stop even for long clips.
    m.head = EDGE_START + EDGE_PERIOD * EDGE_LIMIT;
    for (unsigned f = 0; f < EDGE_PERIOD; f++) {
        advance_field(&m);
        for (unsigned y = 0; y < HEIGHT; ++y) {
            expand_line(line, &m, lut, y);
            for (unsigned i = 0; i < sizeof line; ++i)
                assert(line[i] == 0);
        }
    }
    puts("PaperDIY HUD isolation, six scans, full side coverage and pulse limit OK");
}
