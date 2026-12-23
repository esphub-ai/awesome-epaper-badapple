#pragma once
#include "codec.h"
typedef enum { NONE, TOGGLE, REPLAY, FAULT } Action;
typedef struct {
    unsigned raw, stable;
    int64_t since;
} Keys;
static inline Action debounce(Keys *k, unsigned sample, int64_t us) {
    if (sample != k->raw) {
        k->raw = sample;
        k->since = us;
    }
    if (sample == k->stable || us - k->since < 25000)
        return NONE;
    unsigned press = sample & ~k->stable;
    k->stable = sample;
    return (press & 2) ? REPLAY : ((press & 1) ? TOGGLE : NONE);
}
typedef struct {
    int64_t since;
    unsigned frames;
    int fps;
} Meter;
static inline void record_frame(Meter *m, int64_t now) {
    if (m->since < 0) {
        m->since = now;
        return;
    }
    ++m->frames;
    int64_t elapsed = now - m->since;
    if (elapsed >= 1000000) {
        m->fps = (int)((m->frames * 1000000LL + elapsed / 2) / elapsed);
        m->since = now;
        m->frames = 0;
    }
}
// Within the left 40-pixel pillarbox, in source pixels. Keep XOR reference untouched.
static inline void overlay(uint8_t *out, const uint8_t *frame, int fps) {
    static const uint8_t glyph[][7] = {
        {14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14},      {14, 17, 1, 2, 4, 8, 31},
        {30, 1, 1, 14, 1, 1, 30},     {2, 6, 10, 18, 31, 2, 2},     {31, 16, 16, 30, 1, 1, 30},
        {14, 16, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8},       {14, 17, 17, 14, 17, 17, 14},
        {14, 17, 17, 15, 1, 1, 14},   {31, 16, 16, 30, 16, 16, 16}, {30, 17, 17, 30, 16, 16, 16},
        {15, 16, 16, 14, 1, 1, 30},   {0, 0, 0, 14, 0, 0, 0}};
    unsigned code[] = {fps < 0 ? 13 : (unsigned)fps / 10 % 10, fps < 0 ? 13 : (unsigned)fps % 10,
                       10, 11, 12};
    memcpy(out, frame, PIXELS);
#ifdef PAPER_DIY
    // Preserve full-width video outside the 120x138 readout.
    for (unsigned y = 0; y < HUD_ROWS; ++y)
        memset(out + y * STRIDE, 255, GUTTER_BYTES);
    for (unsigned c = 0; c < 5; ++c) {
        const unsigned scale = c < 2 ? 3 : 2;
        const unsigned x0 = 3 + (c < 2 ? 18 * c : 12 * (c - 2));
        const unsigned y0 = c < 2 ? 5 : 31;
        for (unsigned y = 0; y < 7 * scale; ++y)
            for (unsigned x = 0; x < 5 * scale; ++x)
                if (glyph[code[c]][y / scale] & (16u >> (x / scale)))
                    out[(y0 + y) * STRIDE + (x0 + x) / 8] &= ~(128u >> ((x0 + x) % 8));
    }
#else
    for (unsigned y = 0; y < 7; y++) {
        uint8_t *row = out + (y + 5) * STRIDE;
        memset(row, 255, 5);
        for (unsigned c = 0; c < 5; c++)
            for (unsigned x = 0; x < 5; x++) {
                unsigned px = 4 + 6 * c + (c >= 2 ? 2 : 0) + x;
                if (glyph[code[c]][y] & (16 >> x))
                    row[px / 8] &= ~(128 >> (px % 8));
            }
    }
#endif
}
