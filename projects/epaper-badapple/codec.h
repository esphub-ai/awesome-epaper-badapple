#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define WIDTH 320
#define HEIGHT 180
#define STRIDE (WIDTH / 8)
#define PIXELS (STRIDE * HEIGHT)
#ifdef PAPER_DIY
// A 4:3 video occupies x=40..279. Both static gutters are 120
// physical pixels wide. The HUD needs longer pulses than the moving image.
enum { GUTTER = 40, GUTTER_BYTES = GUTTER / 8, HUD_ROWS = 46, HUD_BYTES = HUD_ROWS * GUTTER_BYTES };
// At ~40 scans/s each static pixel gets one target pulse every ~3.2 s.
// Bound the total even if a longer clip is substituted. Do not put a
// maintenance pulse in the four/six-field differential history.
enum { EDGE_START = 16, EDGE_PERIOD = 128, EDGE_LIMIT = 72 };
#endif
#define MAXPACK (PIXELS + 128)
typedef struct {
    uint8_t plane[PIXELS]; // 1 = drive black; MSB first
    uint8_t changes[4][PIXELS];
    uint8_t last[PIXELS];
#ifdef PAPER_DIY
    uint8_t hud_tail[2][HUD_BYTES];
#endif
    unsigned head;
} Motion;
// Match the physical background before applying the first frame difference.
static inline void reset_history(Motion *s, bool black) {
    memset(s->last, black ? 0xff : 0, PIXELS);
    memset(s->changes, 0, sizeof s->changes);
#ifdef PAPER_DIY
    memset(s->hud_tail, 0, sizeof s->hud_tail);
#endif
    s->head = 0;
}
static inline void advance_field(Motion *s) {
    uint8_t *dest = s->changes[s->head++ & 3];
#ifdef PAPER_DIY
    uint8_t *tail = s->hud_tail[(s->head - 1) & 1];
    for (unsigned y = 0; y < HUD_ROWS; ++y)
        memcpy(tail + y * GUTTER_BYTES, dest + y * STRIDE, GUTTER_BYTES);
#endif
    for (int i = 0; i < PIXELS; i++) {
        dest[i] = s->last[i] ^ s->plane[i];
        s->last[i] = s->plane[i];
    }
}
// Each entry represents four pixels expanded 3x horizontally, in wire order.
typedef struct {
    uint8_t bytes[3];
} Quad;
static inline Quad expand4(unsigned ink, unsigned drive) {
    unsigned v = 0;
    for (unsigned m = 8; m; m >>= 1)
        v = (v << 6) | ((drive & m) ? ((ink & m) ? 0x15 : 0x2a) : 0);
    return (Quad){{v >> 16, v >> 8, v}};
}
static inline void expand_line(uint8_t *out, const Motion *s, const Quad *table, unsigned row) {
    const unsigned base = STRIDE * row;
#ifdef PAPER_DIY
    // Distribute the 128 phases over a 16x8 tile. Adjacent pixels are
    // refreshed on different fields. Only one bit per 16-pixel span.
    const unsigned tick = (s->head - 1u) - EDGE_START;
    const unsigned phase = (tick * 53u) & (EDGE_PERIOD - 1);
    const unsigned edge_mask =
        (tick < EDGE_LIMIT * EDGE_PERIOD && (row & 7) == (phase >> 4)) ? (128u >> (phase & 7)) : 0;
#endif
    for (unsigned i = base; i < base + STRIDE; ++i) {
        unsigned d = s->changes[0][i] | s->changes[1][i] | s->changes[2][i] | s->changes[3][i];
#ifdef PAPER_DIY
        unsigned col = i - base;
        if (row < HUD_ROWS && col < GUTTER_BYTES) {
            unsigned t = row * GUTTER_BYTES + col;
            d |= s->hud_tail[0][t] | s->hud_tail[1][t];
        }
        if (col < GUTTER_BYTES || col >= STRIDE - GUTTER_BYTES) {
            if (s->head <= 2)
                d = 255;
            else if ((col & 1) == ((phase >> 3) & 1))
                d |= edge_mask;
        }
#endif
        unsigned b = s->plane[i];
        memcpy(out, table + ((d & 240) | (b >> 4)), 3);
        memcpy(out + 3, table + ((d << 4 & 240) | (b & 15)), 3);
        out += 6;
    }
}
static inline uint32_t le32(const uint8_t *b) {
    return b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24);
}
static inline bool header(const uint8_t *h, unsigned *fps, unsigned *count) {
    *fps = le32(h + 4);
    *count = le32(h + 8);
    return !memcmp(h, "PMV1", 4) && *fps >= 1 && *fps <= 30 && *count && *count <= 54000;
}
bool inflate_frame(uint8_t *, const uint8_t *, unsigned);
static inline bool unpack(uint8_t *frame, uint8_t *work, const uint8_t *payload, unsigned n) {
    if (!n)
        return true;
    if (n > MAXPACK || payload[0] > 2 || n < 2)
        return false;
    if (!inflate_frame(work, payload + 1, n - 1))
        return false;
    if (payload[0] == 2)
        for (unsigned i = STRIDE; i < PIXELS; i++)
            work[i] ^= work[i - STRIDE];
    if (payload[0] == 1) {
        for (unsigned i = 0; i < PIXELS; i++)
            frame[i] ^= work[i];
    } else
        memcpy(frame, work, PIXELS);
    return true;
}
