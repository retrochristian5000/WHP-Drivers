/* Opt-in: run Linux 3.10's own rectangle copy and ours with the same addresses,
 * then compare every command, both shader programs and the corners.
 *
 * "linux_draw.inc" is cut from an unmodified Linux 3.10 radeon driver by
 * tests/radeon_linux_extract.py and is not kept. No hardware is involved. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "r3d_draw.h"
#include "r3d_regs.h"

#define PLACE 0x00F40000u              /* reserve at F4 0000 0000h */
#define AT(offset) (((uint64_t)PLACE << 8) + (offset))
#define PAD 0x80000000u

/* ---- the little of Linux that those functions need ---- */
typedef uint32_t u32;
typedef uint64_t u64;
enum { CHIP_CEDAR = 1, CHIP_REDWOOD, CHIP_JUNIPER, CHIP_CYPRESS, CHIP_HEMLOCK, CHIP_PALM,
    CHIP_SUMO, CHIP_SUMO2, CHIP_BARTS, CHIP_TURKS, CHIP_CAICOS, CHIP_CAYMAN };
struct radeon_ring { uint32_t word[2048]; unsigned count; };
struct radeon_sa_bo { uint32_t *cpu; uint64_t gpu; };
struct radeon_device;
struct primitives {
    void (*set_render_target)(struct radeon_device *, int, int, int, u64);
    void (*cp_set_surface_sync)(struct radeon_device *, u32, u32, u64);
    void (*set_shaders)(struct radeon_device *);
    void (*set_vtx_resource)(struct radeon_device *, u64);
    void (*set_tex_resource)(struct radeon_device *, int, int, int, int, u64, u32);
    void (*set_scissors)(struct radeon_device *, int, int, int, int);
    void (*draw_auto)(struct radeon_device *);
    void (*set_default_state)(struct radeon_device *);
};
struct radeon_device {
    int family;
    struct radeon_ring ring[1];
    struct {
        struct primitives primitives;
        u64 shader_gpu_addr;
        u32 vs_offset, ps_offset, state_offset, state_len;
        int max_dim;
    } r600_blit;
};
#define RADEON_PACKET_TYPE3 3
#define RADEON_RING_TYPE_GFX_INDEX 0
#define RADEON_GPU_PAGE_SIZE 4096
#define __pure
#define __fls(x) (31 - __builtin_clz(x))
#define ror32(x, n) (((x) >> ((n) & 31)) | ((x) << ((32 - (n)) & 31)))
#define ALIGN(x, a) (((x) + (a) - 1) & ~((a) - 1))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define upper_32_bits(n) ((u32)((uint64_t)(n) >> 32))
#define DRM_DEBUG(...) ((void)0)
#define WARN_ON(x) ((void)0)
#define BUG_ON(x) ((void)0)
#define I2F_MAX_BITS 15
#define I2F_MAX_INPUT ((1 << I2F_MAX_BITS) - 1)
#define I2F_FRAC_BITS 23
#define I2F_MASK ((1 << I2F_FRAC_BITS) - 1)
static void radeon_ring_write(struct radeon_ring *r, uint32_t v) { r->word[r->count++] = v; }
static void *radeon_sa_bo_cpu_addr(struct radeon_sa_bo *b) { return b->cpu; }
static u64 radeon_sa_bo_gpu_addr(struct radeon_sa_bo *b) { return b->gpu; }
#undef __BIG_ENDIAN
#include "linux_draw.inc"

static int bad;
static uint32_t linux_words[4096], our_words[4096], memory[R3D_RESERVE / 4];
static unsigned linux_count, our_count;

static void same(const char *what, const uint32_t *a, const uint32_t *b, unsigned count)
{
    unsigned i;
    for (i = 0; i < count; ++i)
        if (a[i] != b[i] && ++bad < 9)
            printf("FAIL %s word %u: ours %08X, Linux %08X\n", what, i, a[i], b[i]);
}

/* Follow the list that Linux calls by address; ours holds it in place. */
static void run_linux(uint32_t *corners)
{
    static struct radeon_device rd;
    struct radeon_sa_bo vb;
    unsigned i, j;
    rd.family = CHIP_SUMO2;
    rd.r600_blit.shader_gpu_addr = AT(R3D_AT_SHADERS);
    rd.r600_blit.vs_offset = 0;
    rd.r600_blit.ps_offset = 256;
    rd.r600_blit.state_offset = 0x10000;
    rd.r600_blit.state_len = ARRAY_SIZE(evergreen_default_state);
    rd.r600_blit.max_dim = 16384;
    rd.r600_blit.primitives = (struct primitives){set_render_target, cp_set_surface_sync,
        set_shaders, set_vtx_resource, set_tex_resource, set_scissors, draw_auto,
        set_default_state};
    vb.cpu = corners;
    vb.gpu = AT(R3D_AT_SHADERS + 512);
    set_default_state(&rd);            /* r600_blit_prepare_copy() */
    set_shaders(&rd);
    r600_kms_blit_copy(&rd, AT(R3D_AT_SOURCE), AT(R3D_AT_TARGET), 4, &vb);
    for (i = 0; i < rd.ring[0].count;) {
        uint32_t head = rd.ring[0].word[i], body = ((head >> 16) & 0x3FFF) + 1;
        if (((head >> 8) & 0xFF) == 0x32) {
            for (j = 0; j < ARRAY_SIZE(evergreen_default_state); ++j)
                linux_words[linux_count++] = evergreen_default_state[j];
        } else {
            for (j = 0; j <= body; ++j) linux_words[linux_count++] = rd.ring[0].word[i + j];
        }
        i += body + 1;
    }
}

static uint32_t our_read(void *c, uint32_t reg) { (void)c; (void)reg; return 0; }
static void our_wait(void *c, uint32_t us) { (void)c; (void)us; }
static void our_write(void *c, uint32_t reg, uint32_t value)
{
    (void)c;
    if (reg == R3D_CP_RB_WPTR) our_count = value;
}

int main(void)
{
    struct r3d_device d;
    uint32_t corners[12];
    unsigned i;
    memset(&d, 0, sizeof(d));
    d.io.window = 0x40000;
    d.io.read = our_read;
    d.io.write = our_write;
    d.io.wait_us = our_wait;
    d.reserve = memory;
    d.place = PLACE;
    d.stage = R3D_COMMANDS_RUN;
    r3d_ring_init(&d.ring, memory, R3D_RING_WORDS);
    if (r3d_draw_test(&d) != R3D_FAULT_TIMEOUT) bad = 1; /* nobody obeys here */
    memcpy(our_words, memory, sizeof(our_words));
    run_linux(corners);

    same("command", our_words, linux_words, linux_count);
    /* After Linux's copy: only our 11-word finish signal, then padding. */
    for (i = linux_count + 11; i < our_count; ++i) if (our_words[i] != PAD) ++bad;
    if (our_count < linux_count + 11 || our_words[linux_count] != 0xC0034300u ||
        our_words[linux_count + 5] != 0xC0044700u) { printf("FAIL finish signal\n"); ++bad; }
    same("corner program", memory + R3D_AT_SHADERS / 4, evergreen_vs, ARRAY_SIZE(evergreen_vs));
    same("pixel program", memory + R3D_AT_SHADERS / 4 + 64, evergreen_ps, ARRAY_SIZE(evergreen_ps));
    same("corner", memory + R3D_AT_SHADERS / 4 + 128, corners, 12);
    printf("%s: %u command words, %u shader words and 12 corner words %s Linux 3.10\n",
           bad ? "FAIL" : "PASS", linux_count,
           (unsigned)(ARRAY_SIZE(evergreen_vs) + ARRAY_SIZE(evergreen_ps)),
           bad ? "compared with" : "match");
    return bad != 0;
}
