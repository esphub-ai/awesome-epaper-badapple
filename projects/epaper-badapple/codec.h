#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define WIDTH 320
#define HEIGHT 180
#define STRIDE (WIDTH / 8)
#define PIXELS (STRIDE * HEIGHT)
#define MAXPACK (PIXELS + 128)
typedef struct {
    uint8_t plane[PIXELS]; // 1 = drive black; MSB first
    uint8_t changes[4][PIXELS];
    uint8_t last[PIXELS];
    unsigned head;
} Motion;
// Match the physical background before applying the first frame difference.
static inline void reset_history(Motion *s, bool black) {
    memset(s->last, black ? 0xff : 0, PIXELS);
    memset(s->changes, 0, sizeof s->changes);
    s->head = 0;
}
static inline void advance_field(Motion *s) {
    uint8_t *dest = s->changes[s->head++ & 3];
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
    for (unsigned i = base; i < base + STRIDE; ++i) {
        unsigned d = s->changes[0][i] | s->changes[1][i] | s->changes[2][i] | s->changes[3][i];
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
