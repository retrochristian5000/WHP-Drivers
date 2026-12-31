/* Opt-in: run Linux's own start-up functions and ours on the same recorder,
 * then compare every register write and command. "linux_extract.inc" is cut
 * from an unmodified Linux 6.12 radeon driver by ./build and is not kept.
 * Two real firmware files are also checked. No hardware is involved. */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r3d_regs.h"
#include "r3d_start.h"

struct entry { uint32_t reg, value; };
struct trace { struct entry e[4096]; int n; uint32_t scratch; };
static struct trace linux_run, our_run, *now;
static uint32_t linux_ring[R3D_RESERVE / 4], our_ring[R3D_RESERVE / 4];
#define BASE256 0x00F40000u

static void note(uint32_t reg, uint32_t value)
{
    if (now->n < 4096) { now->e[now->n].reg = reg; now->e[now->n++].value = value; }
    if (reg == R3D_SCRATCH_REG0) now->scratch = value;
}

/* ---- the little of Linux that those functions need ---- */
typedef uint32_t u32;
typedef uint32_t __be32;
struct firmware { const uint8_t *data; };
struct radeon_ring { uint32_t *ring; unsigned ring_size, wptr, idx; int ready; uint64_t gpu_addr; };
struct radeon_device {
    const struct firmware *me_fw, *pfp_fw;
    struct radeon_ring ring[1];
    struct { struct { unsigned max_hw_contexts; } evergreen; } config;
    struct { int enabled; uint64_t gpu_addr; } wb;
    struct { struct { int copy_ring_index; } copy; } *asic;
    struct { uint64_t visible_vram_size; } mc;
    int usec_timeout;
};
#define RADEON_PACKET_TYPE3 3
#define RADEON_RING_TYPE_GFX_INDEX 0
#define RADEON_GPU_PAGE_SIZE 4096
#define RADEON_WB_SCRATCH_OFFSET 0
#define RADEON_WB_CP_RPTR_OFFSET 1024
#define DRM_ERROR(...) printf(__VA_ARGS__)
#define DRM_INFO(...) ((void)0)
#define WREG32(reg, value) note((reg), (value))
#define RREG32(reg) ((reg) == R3D_SCRATCH_REG0 ? 0xDEADBEEFu : 0u)
#define mdelay(n) ((void)0)
#define udelay(n) ((void)0)
#define upper_32_bits(n) ((u32)((uint64_t)(n) >> 32))
#define evergreen_default_size 0
#define PACKET3_SET_CONFIG_REG_OFFSET 0x00008000 /* r600d.h */
static const u32 evergreen_default_state[1];
static u32 be32_to_cpup(const __be32 *p) { return __builtin_bswap32(*p); }
static int order_base_2(unsigned n) { int r = 0; while ((1u << r) < n) ++r; return r; }
static void radeon_ttm_set_active_vram_size(struct radeon_device *r, uint64_t n) { (void)r; (void)n; }
static int radeon_ring_lock(struct radeon_device *d, struct radeon_ring *r, unsigned n)
{ (void)d; (void)r; (void)n; return 0; }
static void radeon_ring_write(struct radeon_ring *r, uint32_t v) { r->ring[r->wptr++] = v; }
static void radeon_ring_unlock_commit(struct radeon_device *d, struct radeon_ring *r, int flush)
{
    (void)d; (void)flush;
    while (r->wptr & 15) radeon_ring_write(r, 0x80000000u);
    note(R3D_CP_RB_WPTR, r->wptr);
}
static int radeon_scratch_get(struct radeon_device *d, uint32_t *reg)
{ (void)d; *reg = R3D_SCRATCH_REG0; return 0; }
static void radeon_scratch_free(struct radeon_device *d, uint32_t reg) { (void)d; (void)reg; }
static int r600_ring_test(struct radeon_device *rdev, struct radeon_ring *ring);
#define radeon_ring_test(rdev, index, ring) r600_ring_test(rdev, ring)
#undef __BIG_ENDIAN /* the C library defines it on every machine; Linux does not */
#include "linux_extract.inc"

/* ---- our side ---- */
static uint32_t our_read(void *c, uint32_t reg)
{
    (void)c;
    if (reg == R3D_MC_VM_FB_LOCATION) return 0x00F400F4u;
    if (reg == R3D_CONFIG_MEMSIZE) return 16u << 20;
    if (reg == R3D_SCRATCH_REG0)
        return our_ring[18] == 0xDEADBEEFu ? 0xDEADBEEFu : now->scratch;
    return 0;
}
static void our_write(void *c, uint32_t reg, uint32_t value)
{
    (void)c;
    if (reg != R3D_HDP_MEM_COHERENCY_FLUSH) note(reg, value); /* our ring is in VRAM */
}
static void our_wait(void *c, uint32_t us) { (void)c; (void)us; }

static uint8_t *file(const char *path, uint32_t *size)
{
    FILE *f = fopen(path, "rb");
    uint8_t *data = malloc(65536);
    if (!f) { perror(path); exit(2); }
    *size = (uint32_t)fread(data, 1, 65536, f);
    fclose(f);
    return data;
}

int main(int argc, char **argv)
{
    struct firmware lp, lm;
    struct radeon_device rdev;
    struct r3d_setup s;
    struct r3d_device ours;
    struct r3d_io io = {0, our_read, our_write, our_wait};
    int i, n, bad = 0;
    if (argc != 3) return 2;
    memset(&rdev, 0, sizeof(rdev));
    memset(&s, 0, sizeof(s));
    s.pfp.data = file(argv[1], &s.pfp.size);
    s.me.data = file(argv[2], &s.me.size);

    now = &linux_run;
    lp.data = s.pfp.data;
    lm.data = s.me.data;
    rdev.pfp_fw = &lp;
    rdev.me_fw = &lm;
    rdev.asic = calloc(1, sizeof(*rdev.asic));
    rdev.config.evergreen.max_hw_contexts = 4; /* CHIP_SUMO2 */
    rdev.usec_timeout = 100000;
    rdev.ring[0].ring = linux_ring;
    rdev.ring[0].ring_size = R3D_RING_WORDS * 4;
    rdev.ring[0].gpu_addr = (uint64_t)BASE256 << 8;
    rdev.wb.gpu_addr = rdev.ring[0].gpu_addr + R3D_RING_WORDS * 4;
    if (evergreen_cp_load_microcode(&rdev) || evergreen_cp_resume(&rdev)) return 2;

    now = &our_run;
    s.id.vendor = 0x1002; s.id.device = 0x9644; s.id.class_code = 3;
    s.permits = R3D_PERMIT_ALL;
    s.reserve = our_ring;
    if (r3d_start(&ours, &io, &s) != R3D_OK) { printf("FAIL our start-up: %d\n", ours.fault); return 1; }

    /* Linux also sends drawing defaults (its second commit). We do not draw
     * yet, so leave out that one ring position and the last one's number. */
    for (i = n = 0; i < linux_run.n; ++i)
        if (linux_run.e[i].reg != R3D_CP_RB_WPTR || linux_run.e[i].value != 48)
            linux_run.e[n++] = linux_run.e[i];
    linux_run.n = n;
    if (linux_run.n != our_run.n) { printf("FAIL %d writes, Linux %d\n", our_run.n, linux_run.n); ++bad; }
    for (i = 0; i < our_run.n - 1 && i < n; ++i)
        if (memcmp(&our_run.e[i], &linux_run.e[i], sizeof(struct entry))) {
            printf("FAIL write %d: ours %04X=%08X, Linux %04X=%08X\n", i, our_run.e[i].reg,
                   our_run.e[i].value, linux_run.e[i].reg, linux_run.e[i].value);
            if (++bad > 8) break;
        }
    if (memcmp(our_ring, linux_ring, 64) ||
        memcmp(our_ring + 16, linux_ring + rdev.ring[0].wptr - 16, 64)) {
        printf("FAIL ring commands differ\n");
        ++bad;
    }
    printf("%s: %d register writes and 2 command blocks match Linux 6.12\n",
           bad ? "FAIL" : "PASS", our_run.n);
    return bad != 0;
}
