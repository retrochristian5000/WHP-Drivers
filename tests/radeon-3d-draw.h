/* The drawing half of the simulated engine in radeon-3d.c.
 *
 * It decodes the drawing commands and both shader programs by itself, from the
 * field layouts in Linux's evergreend.h and Mesa's eg_sq.h (r600 driver). It
 * knows only what a rectangle copy needs and refuses everything else. Drawn
 * pixels stay in a pretend cache until a command flushes it. */
#ifndef RADEON_3D_DRAW_H
#define RADEON_3D_DRAW_H

enum draw_trouble { NO_TROUBLE, DRAWS_NOTHING, NEVER_DONE, ONE_BIT_WRONG, SPOILS_SOURCE,
                    STRAY_BEFORE, STRAY_AFTER };

#define CONTEXT(reg) (state.context[((reg) - 0x28000) / 4])

struct draw_state {
    uint32_t context[0x400], defaults[0x400], resource[0x600], sampler[8];
    uint32_t primitive, index_type, instances, mode;
    uint32_t fresh_bits[8], fresh_from[8], fresh_to[8];
    uint32_t *done, done_value;
    int fresh, recording, pending_count;
    uint32_t pending_at[4096], pending[4096];
};
static struct draw_state state;
static enum draw_trouble trouble;
static int drawings;
static const char *refusal;

static int refuse_drawing(const char *why) { refusal = why; return 0; }

/* Video memory by GPU address, in words; 0 if outside. */
static uint32_t *gpu_memory(uint32_t address, uint32_t bytes)
{
    uint32_t at = address - (FB_BASE << 24);
    return (at & 3) || at >= VRAM_BYTES || bytes > VRAM_BYTES - at ? 0 : vram + at / 4;
}

/* Did a SURFACE_SYNC empty this cache for this memory since the last drawing? */
static int synced(uint32_t bit, uint32_t address, uint32_t bytes)
{
    int i;
    for (i = 0; i < state.fresh; ++i)
        if ((state.fresh_bits[i] & bit) && state.fresh_from[i] <= address >> 8 &&
            state.fresh_to[i] >= (address + bytes + 255) >> 8) return 1;
    return 0;
}

static void flush_pixels(void)
{
    int i;
    for (i = 0; i < state.pending_count; ++i) vram[state.pending_at[i]] = state.pending[i];
    state.pending_count = 0;
}

static float as_float(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, 4);
    return value;
}

/* Run the corner program for one corner: position and parameter 0. */
static int corner_program(uint32_t corner, float position[4], float parameter[4])
{
    const uint32_t *code = gpu_memory(CONTEXT(0x2885C) << 8, 64), *buffer = state.resource + 0x580;
    float r[2][4];
    uint32_t cf, i, seen = 0, limit = CONTEXT(0x28860) & 0xFF;
    memset(r, 0, sizeof(r));
    if (!code || !synced(1u << 27, CONTEXT(0x2885C) << 8, 64) || limit > 2)
        return refuse_drawing("corner program");
    for (cf = 0; cf < 4; ++cf) {
        uint32_t a = code[cf * 2], b = code[cf * 2 + 1], op = (b >> 22) & 0xFF;
        if (op == 2) {                              /* reads from the corner buffer */
            uint32_t count = ((b >> 10) & 0x3F) + 1;
            if ((a + count * 2) * 8 > 64) return refuse_drawing("read outside the program");
            for (i = 0; i < count; ++i) {
                const uint32_t *f = code + a * 2 + i * 4;
                uint32_t to = f[1] & 0x7F, stride = (buffer[2] >> 8) & 0x7FF, c;
                uint32_t offset = corner * stride + (f[2] & 0xFFFF);
                const uint32_t *data;
                if ((f[0] & 0x1F) || ((f[0] >> 8) & 0xFF) || to >= limit || /* fetch, buffer 0 */
                    ((f[1] >> 22) & 0x3F) != 0x1E || buffer[7] >> 30 != 3 || /* two floats */
                    (buffer[2] & 0xFF) || buffer[1] + 1 != 3 * stride ||
                    offset + 8 > buffer[1] + 1 || buffer[3] != 0x3440 || /* in order */
                    !synced(1u << 23, buffer[0], buffer[1] + 1))
                    return refuse_drawing("corner buffer");
                data = gpu_memory(buffer[0] + offset, 8);
                if (!data) return refuse_drawing("corner address");
                for (c = 0; c < 4; ++c) {
                    uint32_t pick = (f[1] >> (9 + 3 * c)) & 7;
                    if (pick != 4 && pick != 5 && pick > 1) return refuse_drawing("corner pick");
                    r[to][c] = pick == 4 ? 0.0f : pick == 5 ? 1.0f : as_float(data[pick]);
                }
            }
        } else if (op == 0x54) {                    /* hand on a register */
            uint32_t type = (a >> 13) & 3, from = (a >> 15) & 0x7F;
            if ((b & 0xFFF) != 0x688 || from >= limit) return refuse_drawing("corner output");
            if (type == 1 && (a & 0x1FFF) == 60) { memcpy(position, r[from], 16); seen |= 1; }
            else if (type == 2 && !(a & 0x1FFF)) { memcpy(parameter, r[from], 16); seen |= 2; }
            else return refuse_drawing("corner output place");
            if (b & (1u << 21)) return seen == 3 || refuse_drawing("corner output missing");
        } else return refuse_drawing("corner instruction");
    }
    return refuse_drawing("corner program never ends");
}

/* Word number of a pixel in an 8 by 8 tiled picture. The order inside a tile is
 * this test's own; both pictures use it, so a copy does not depend on it. */
static uint32_t tiled(uint32_t x, uint32_t y, uint32_t tiles_across)
{
    return ((y / 8) * tiles_across + x / 8) * 64 + ((y & 7) * 8 + (x & 7));
}

/* Run the pixel program for the interpolated parameter (s, t). */
static int pixel_program(float s, float t, uint32_t *color)
{
    const uint32_t *code = gpu_memory(CONTEXT(0x28840) << 8, 80), *picture = state.resource;
    float r[4];
    uint32_t cf, i, loaded = 0, have_color = 0;
    memset(r, 0, sizeof(r));
    if (!code || !synced(1u << 27, CONTEXT(0x28840) << 8, 80) || (CONTEXT(0x28844) & 0xFF) != 1 ||
        CONTEXT(0x2884C) != 2)
        return refuse_drawing("pixel program");
    for (cf = 0; cf < 4; ++cf) {
        uint32_t a = code[cf * 2], b = code[cf * 2 + 1], op = (b >> 22) & 0xFF;
        if (((b >> 26) & 0xF) == 8) {               /* interpolate parameter 0 */
            uint32_t count = ((b >> 18) & 0x7F) + 1;
            for (i = 0; i < count; ++i) {
                const uint32_t *f = code + ((a & 0x3FFFFF) + i) * 2;
                if (((f[1] >> 7) & 0x7FF) != 0xD6 || ((f[0] >> 13) & 0x1FF) != 448 ||
                    (f[0] & 0x1FF) || ((f[0] >> 10) & 3) != (i & 1 ? 0u : 1u) ||
                    ((f[1] >> 21) & 0x7F) || ((f[1] >> 29) & 3) != i || f[0] >> 31 != (i == 3))
                    return refuse_drawing("interpolation");
                if (f[1] & 16) r[i] = i ? t : s;
            }
            if (count != 4) return refuse_drawing("interpolation length");
            loaded = 1;
        } else if (op == 1) {                       /* look up one source pixel */
            const uint32_t *f = code + a * 2, *from;
            uint32_t w = ((picture[0] >> 18) & 0x3FFF) + 1, h = (picture[1] & 0x3FFF) + 1;
            uint32_t across = ((picture[0] >> 6) & 0xFFF) + 1, at;
            if (!loaded || f[0] != 0x10 || (f[1] & 0x7F) || ((f[1] >> 9) & 0xFFF) != 0x688 ||
                f[1] >> 28 || ((f[2] >> 15) & 0x1F) || ((f[2] >> 20) & 0x3F) != 8)
                return refuse_drawing("lookup");
            /* A plain 2D picture, tiled, 8 bits a color, in order, one level;
             * the sampler clamps and never mixes pixels. */
            if ((picture[0] & 0x3F) != 1 || picture[1] >> 28 != 2 || picture[4] != 0x06880000 ||
                picture[5] || picture[6] || picture[7] != 0x8000001A ||
                state.sampler[0] != 0x12 || state.sampler[1] || state.sampler[2])
                return refuse_drawing("source picture");
            if (!synced(1u << 23, picture[2] << 8, across * h * 32)) /* 8 pixels of 4 bytes */
                return refuse_drawing("source not synced");
            if (r[0] < 0 || r[1] < 0 || r[0] >= w || r[1] >= h) return refuse_drawing("lookup outside");
            at = tiled((uint32_t)r[0], (uint32_t)r[1], across);
            from = gpu_memory((picture[2] << 8) + at * 4, 4);
            if (!from) return refuse_drawing("source address");
            *color = *from;
            have_color = 1;
        } else if (op == 0x54) {
            if (a || (b & 0xFFF) != 0x688 || !(b & (1u << 21)) || !have_color)
                return refuse_drawing("pixel output");
            return 1;
        } else return refuse_drawing("pixel instruction");
    }
    return refuse_drawing("pixel program never ends");
}

static int put_pixel(uint32_t address, uint32_t color)
{
    uint32_t *to = gpu_memory(address, 4);
    if (!to || state.pending_count == 4096) return refuse_drawing("target address");
    state.pending_at[state.pending_count] = (uint32_t)(to - vram);
    state.pending[state.pending_count++] = color;
    return 1;
}

static int draw_rectangle(uint32_t corners, uint32_t initiator)
{
    float p[3][4], q[3][4];
    uint32_t i, x, y, color = 0, base = CONTEXT(0x28C60) << 8;
    uint32_t across = CONTEXT(0x28C64) + 1, tiles = CONTEXT(0x28C68) + 1;
    uint32_t right = CONTEXT(0x28034) & 0xFFFF, bottom = CONTEXT(0x28034) >> 16;
    ++drawings;
    if (corners != 3 || initiator != 2 || state.primitive != 0x11 || state.index_type ||
        state.instances != 1 || state.mode != 1)
        return refuse_drawing("draw command");
    if (reg[0x8E2C / 4] != 0x10001000) return refuse_drawing("shared memory not divided");
    /* Write all colors, no clipping, positions already in pixels, no blending,
     * pixel centers at one half, one parameter. */
    if (CONTEXT(0x28238) != 15 || CONTEXT(0x2823C) != 15 || CONTEXT(0x28810) != 0x10000 ||
        CONTEXT(0x28818) != 0x100 || CONTEXT(0x28808) != 0x00CC0010 || CONTEXT(0x28780) ||
        CONTEXT(0x28C08) != 5 || CONTEXT(0x286CC) != 0x20000001 || CONTEXT(0x28800))
        return refuse_drawing("drawing defaults");
    if (CONTEXT(0x28C70) != ((0x1Au << 2) | (2u << 8) | (1u << 24)) || CONTEXT(0x28C74) ||
        CONTEXT(0x28C78) != ((across * 8 - 1) | ((tiles / across * 8 - 1) << 16)))
        return refuse_drawing("target");
    if (CONTEXT(0x28030) || CONTEXT(0x28240) != 1u << 31 || CONTEXT(0x28204) != 1u << 31 ||
        CONTEXT(0x28244) != CONTEXT(0x28034) || CONTEXT(0x28208) != CONTEXT(0x28034) ||
        right > across * 8 || bottom > tiles / across * 8)
        return refuse_drawing("drawing limits");
    for (i = 0; i < 3; ++i)
        if (!corner_program(i, p[i], q[i])) return 0;
    if (p[0][0] != p[1][0] || p[1][1] != p[2][1] || p[2][0] <= p[1][0] || p[1][1] <= p[0][1])
        return refuse_drawing("not a rectangle");
    for (y = 0; y < bottom; ++y)
        for (x = 0; x < right; ++x) {
            float cx = (float)x + 0.5f, cy = (float)y + 0.5f, u, v;
            if (cx < p[0][0] || cx >= p[2][0] || cy < p[0][1] || cy >= p[1][1]) continue;
            v = (cy - p[0][1]) / (p[1][1] - p[0][1]);
            u = (cx - p[1][0]) / (p[2][0] - p[1][0]);
            if (!pixel_program(q[0][0] + v * (q[1][0] - q[0][0]) + u * (q[2][0] - q[1][0]),
                               q[0][1] + v * (q[1][1] - q[0][1]) + u * (q[2][1] - q[1][1]),
                               &color)) return 0;
            if (trouble == ONE_BIT_WRONG && x == 63 && y == 63) color ^= 1;
            if (trouble != DRAWS_NOTHING && !put_pixel(base + tiled(x, y, across) * 4, color))
                return 0;
        }
    state.fresh = 0;
    return 1;
}

/* One drawing-related command. Returns 0 if it is unknown or wrong. */
static int drawing_command(uint32_t op, const uint32_t *word, uint32_t body)
{
    uint32_t i, *bank = op == 0x69 ? state.context : op == 0x6D ? state.resource : state.sampler;
    uint32_t room = op == 0x69 ? 0x400 : op == 0x6D ? 0x600 : 8;
    switch (op) {
    case 0x12:                                      /* CLEAR_STATE */
        memcpy(state.context, state.defaults, sizeof(state.context));
        return body == 1;
    case 0x4A:                                      /* record the defaults */
        state.recording = word[0] == 2u << 28;
        return body == 1 && (state.recording || word[0] == 3u << 28);
    case 0x69: case 0x6D: case 0x6E:
        if (body < 2 || word[0] + body - 1 > room) return 0;
        for (i = 1; i < body; ++i) bank[word[0] + i - 1] = word[i];
        if (state.recording) memcpy(state.defaults + word[0], word + 1, (body - 1) * 4);
        return 1;
    case 0x6F: return 1;                            /* vertex base and loop constants */
    case 0x28: return body == 2 && word[0] == 1u << 31 && word[1] == 1u << 31;
    case 0x18: state.mode = word[0]; return body == 1;
    case 0x2A: state.index_type = word[0]; return body == 1;
    case 0x2F: state.instances = word[0]; return body == 1;
    case 0x2D: return body == 2 && draw_rectangle(word[0], word[1]);
    case 0x43:                                      /* SURFACE_SYNC */
        if (body != 4 || !word[3]) return 0;
        if ((word[0] & (1u << 25)) && (word[0] & (1u << 6)) &&
            word[2] == CONTEXT(0x28C60) && word[1] >= CONTEXT(0x28C68) / 4 + 1) flush_pixels();
        if (state.fresh == 8) return 0;
        state.fresh_bits[state.fresh] = word[0];
        state.fresh_from[state.fresh] = word[2];
        state.fresh_to[state.fresh++] = word[1] == 0xFFFFFFFFu ? word[1] : word[2] + word[1];
        return 1;
    case 0x47: {                                    /* flush, then write one word */
        uint32_t *picture = gpu_memory(CONTEXT(0x28C60) << 8, 4);
        state.done = gpu_memory(word[1], 4);
        if (body != 5 || word[0] != 0x514 || word[2] != 1u << 29 || !state.done || !picture)
            return 0;
        flush_pixels();
        if (trouble == STRAY_BEFORE) picture[-1] = 0;
        if (trouble == STRAY_AFTER) picture[4096 + 1023] = 0;
        if (trouble == SPOILS_SOURCE) *gpu_memory(state.resource[2] << 8, 4) ^= 0x80000000u;
        /* The processor sees it only after the next 5480h write. */
        state.done_value = word[3];
        if (trouble == NEVER_DONE) state.done = 0;
        return 1;
    }
    default: return 0;
    }
}

#endif
