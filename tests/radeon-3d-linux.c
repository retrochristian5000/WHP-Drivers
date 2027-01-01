/* Opt-in: run Linux's own start-up functions and ours on the same recorder,
 * then compare every register write, memory table and command.
 *
 * "linux_extract.inc" is cut from an unmodified Linux 6.12 radeon driver by
 * tests/radeon_linux_extract.py and is not kept. The real firmware files are
 * also checked. No hardware is involved.
 *
 * With "list" as a fourth argument it instead prints every register that
 * Linux's 3D start-up writes, and whether ours writes it too. */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r3d_regs.h"
#include "r3d_start.h"

#define REG_SPACE 0x40000u
#define BASE256   0x00F40000u          /* video memory starts at F4 0000 0000h */
#define AT(offset) (((uint64_t)BASE256 << 8) + (offset))

struct entry { uint32_t reg, value; int part; };
struct recorder {
    struct entry e[16384];
    int n, part, ring_works;
    uint32_t file[REG_SPACE / 4];      /* registers remember what was written */
    uint32_t memory[R3D_RESERVE / 4];
};
static struct recorder linux_run, our_run, *now;

static uint32_t get(uint32_t reg)
{
    if (reg == R3D_SCRATCH_REG0 && now->ring_works) return 0xDEADBEEFu;
    if (reg == 0x0E50) return 0;       /* SRBM_STATUS: memory controller idle */
    if (reg == 0x1470) return 1u << 4; /* page table flush finished */
    return now->file[reg / 4];
}

static void put(uint32_t reg, uint32_t value)
{
    if (reg >= REG_SPACE || now->n >= 16384) { printf("FAIL recorder limit\n"); exit(1); }
    now->e[now->n].reg = reg;
    now->e[now->n].part = now->part;
    now->e[now->n++].value = value;
    now->file[reg / 4] = value;
}

/* ---- the little of Linux that those functions need ---- */
typedef uint32_t u32;
typedef uint64_t u64;
typedef uint32_t __be32;
struct firmware { const uint8_t *data; };
struct radeon_bo { int unused; };
struct radeon_ring { uint32_t *ring; unsigned ring_size, wptr, idx; int ready; uint64_t gpu_addr; };
struct evergreen_mc_save { u32 vga_render_control, vga_hdp_control; bool crtc_enabled[6]; };
struct cs_section_def;
enum family { CHIP_CEDAR = 1, CHIP_RV770, CHIP_RV740, CHIP_REDWOOD, CHIP_JUNIPER, CHIP_CYPRESS,
    CHIP_HEMLOCK, CHIP_PALM, CHIP_SUMO, CHIP_SUMO2, CHIP_BARTS, CHIP_TURKS, CHIP_CAICOS,
    CHIP_CAYMAN, CHIP_ARUBA, CHIP_TAHITI, CHIP_BONAIRE };
struct radeon_device {
    enum family family;
    unsigned flags, num_crtc;
    struct { unsigned device; } *pdev;
    const struct firmware *me_fw, *pfp_fw, *rlc_fw;
    struct radeon_ring ring[1];
    struct {
        struct {
            unsigned num_ses, max_pipes, max_tile_pipes, max_simds, max_backends, max_gprs,
                max_threads, max_stack_entries, max_hw_contexts, max_gs_threads,
                sx_max_export_size, sx_max_export_pos_size, sx_max_export_smx_size,
                sq_num_cf_insts, sx_num_of_sets, sc_prim_fifo_size, sc_hiz_tile_fifo_size,
                sc_earlyz_tile_fifo_size, active_simds, tile_config, backend_map;
        } evergreen;
        struct { unsigned max_shader_engines, max_simds_per_se; } cayman;
    } config;
    struct { int enabled; uint64_t gpu_addr; } wb;
    struct { struct { int copy_ring_index; } copy; } *asic;
    struct { uint64_t visible_vram_size, vram_start, vram_end, gtt_start, gtt_end, gtt_size, agp_base; } mc;
    struct { struct radeon_bo *robj; uint64_t table_addr; int ready; } gart;
    struct { uint64_t gpu_addr; } vram_scratch;
    struct { uint64_t addr; } dummy_page;
    struct { int enabled; unsigned rptr; } ih;
    struct {
        struct radeon_bo *save_restore_obj, *clear_state_obj, *cp_table_obj;
        uint64_t save_restore_gpu_addr, clear_state_gpu_addr, cp_table_gpu_addr;
        volatile uint32_t *sr_ptr, *cs_ptr, *cp_table_ptr;
        const u32 *reg_list;
        u32 reg_list_size, clear_state_size, cp_table_size;
        const struct cs_section_def *cs_data;
    } rlc;
    int usec_timeout, dev;
};
#define RADEON_PACKET_TYPE0 0
#define RADEON_PACKET_TYPE3 3
#define RADEON_IS_AGP 1
#define RADEON_IS_IGP 2
#define RADEON_RING_TYPE_GFX_INDEX 0
#define RADEON_GPU_PAGE_SIZE 4096
#define PAGE_SIZE 4096
#define RADEON_GEM_DOMAIN_VRAM 0
#define RADEON_WB_SCRATCH_OFFSET 0
#define RADEON_WB_CP_RPTR_OFFSET 1024
#define PACKET3_SET_CONFIG_REG_OFFSET 0x00008000    /* r600d.h */
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define DRM_ERROR(...) printf(__VA_ARGS__)
#define DRM_INFO(...) ((void)0)
#define dev_warn(dev, ...) printf(__VA_ARGS__)
#define dev_err(dev, ...) printf(__VA_ARGS__)
#define pr_warn(...) printf(__VA_ARGS__)
#define WREG32(reg, value) put((reg), (value))
#define RREG32(reg) get(reg)
#define RREG32_RCU(reg) 0u
#define WREG32_AND(reg, mask) put((reg), get(reg) & (mask))
#define mdelay(n) ((void)0)
#define udelay(n) ((void)0)
#define upper_32_bits(n) ((u32)((uint64_t)(n) >> 32))
#define lower_32_bits(n) ((u32)(n))
#define cpu_to_le32(n) (n)
#define unlikely(x) (x)
#define DC_HPDx_INT_CONTROL(x) (DC_HPD1_INT_CONTROL + (x) * 0xc) /* evergreen.c */
#define hweight32 __builtin_popcount
#define ASIC_IS_NODCE(r) 0
#define ASIC_IS_DCE5(r) 0
#define ASIC_IS_DCE6(r) 0
#define radeon_wait_for_vblank(r, i) ((void)0)
#define radeon_get_vblank_counter(r, i) 0u
#define evergreen_is_dp_sst_stream_enabled(r, i, d) ((void)(d), 0)
#define evergreen_blank_dp_output(r, d) ((void)0)
#define radeon_mc_wait_for_idle(r) evergreen_mc_wait_for_idle(r)
#define evergreen_fix_pci_max_read_req_size(r) ((void)0)
#define r6xx_remap_render_backend(r, a, b, c, d) (0)
#define radeon_gart_table_vram_pin(r) 0
#define radeon_bo_create(r, size, ...) 0
#define radeon_bo_reserve(b, w) 0
#define radeon_bo_unreserve(b) ((void)0)
#define radeon_bo_kunmap(b) ((void)0)
#define radeon_bo_pin(b, d, addr) 0
#define radeon_bo_kmap(b, p) 0
#define sumo_rlc_fini(r) ((void)0)
#define cik_get_csb_size(r) 0
#define si_get_csb_size(r) 0
#define cik_get_csb_buffer(r, p) ((void)0)
#define si_get_csb_buffer(r, p) ((void)0)
#define cik_init_cp_pg_table(r) ((void)0)
#define cayman_cp_int_cntl_setup(r, i, v) ((void)0)
#define REG_SET(field, v) (((v) << field##_SHIFT) & field##_MASK)
#define CAYMAN_DMA1_CNTL 0
#define R_000300_VGA_RENDER_CONTROL 0x300
#define C_000300_VGA_VSTATUS_CNTL 0xFFFCFFFF
#define VGA_RENDER_CONTROL 0x300
#define VGA_HDP_CONTROL 0x328
#define VGA_MEMORY_DISABLE (1 << 4)
#define RLC_SAVE_RESTORE_LIST_END_MARKER 0x00000000 /* evergreen.c */
#define RLC_CLEAR_STATE_END_MARKER 0x00000001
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
    put(R3D_CP_RB_WPTR, r->wptr);
}
static int radeon_scratch_get(struct radeon_device *d, uint32_t *reg)
{ (void)d; *reg = R3D_SCRATCH_REG0; now->ring_works = 1; return 0; }
static void radeon_scratch_free(struct radeon_device *d, uint32_t reg) { (void)d; (void)reg; }
static int r600_ring_test(struct radeon_device *rdev, struct radeon_ring *ring);
#define radeon_ring_test(rdev, index, ring) r600_ring_test(rdev, ring)
#undef __BIG_ENDIAN /* the C library defines it on every machine; Linux does not */
#include "linux_extract.inc"

static const struct firmware *firmware(const char *path)
{
    struct firmware *f = calloc(1, sizeof(*f));
    uint8_t *data = calloc(1, 65536);
    FILE *in = fopen(path, "rb");
    if (!in || !fread(data, 1, 65536, in)) { perror(path); exit(2); }
    fclose(in);
    f->data = data;
    return f;
}


#define LINUX_TABLE(r, t) radeon_program_register_sequence(r, t, ARRAY_SIZE(t))
enum { VALUES = 1, SETUP, POWER, ENGINE, MEMORY_PATH, PAGE_TABLES };

/* Linux's order for this chip. The last two parts are ones we leave out. */
static void run_linux(char **files, int everything)
{
    static struct radeon_device rd;
    static struct radeon_bo bo;
    struct radeon_device *r = &rd;
    r->family = CHIP_SUMO2;
    r->flags = RADEON_IS_IGP;
    r->num_crtc = 2;
    r->usec_timeout = 10;
    r->pdev = calloc(1, sizeof(*r->pdev));
    r->pdev->device = 0x9644;
    r->asic = calloc(1, sizeof(*r->asic));
    r->pfp_fw = firmware(files[0]);
    r->me_fw = firmware(files[1]);
    r->rlc_fw = firmware(files[2]);
    r->gart.robj = &bo;
    r->ring[0].ring = now->memory;
    r->ring[0].ring_size = R3D_RING_WORDS * 4;
    r->ring[0].gpu_addr = AT(0);
    r->wb.gpu_addr = AT(R3D_AT_REPLY);
    r->mc.vram_start = AT(0);
    r->mc.vram_end = AT(512u << 20) - 1;
    r->rlc.save_restore_gpu_addr = AT(R3D_AT_SAVED);
    r->rlc.clear_state_gpu_addr = AT(R3D_AT_CLEAR);
    r->rlc.sr_ptr = now->memory + R3D_AT_SAVED / 4;
    r->rlc.cs_ptr = now->memory + R3D_AT_CLEAR / 4;
    r->rlc.reg_list = sumo_rlc_save_restore_register_list;
    r->rlc.reg_list_size = ARRAY_SIZE(sumo_rlc_save_restore_register_list);
    r->rlc.cs_data = evergreen_cs_data;

    now->part = VALUES;
    LINUX_TABLE(r, supersumo_golden_registers);
    LINUX_TABLE(r, sumo_golden_registers);
    if (everything) {
        now->part = MEMORY_PATH;
        evergreen_mc_program(r);
        now->part = PAGE_TABLES;
        evergreen_pcie_gart_enable(r);
    }
    now->part = SETUP;
    evergreen_gpu_init(r);
    now->part = POWER;
    if (sumo_rlc_init(r)) exit(2);
    r600_disable_interrupts(r);
    if (evergreen_rlc_resume(r)) exit(2);
    evergreen_disable_interrupt_state(r);
    now->part = ENGINE;
    if (evergreen_cp_load_microcode(r) || evergreen_cp_resume(r)) exit(2);
}

/* ---- our side ---- */
static uint32_t pair_index;
static uint32_t our_read(void *c, uint32_t reg)
{
    (void)c;
    if (reg == R3D_MM_DATA) reg = pair_index;
    if (reg == R3D_MC_VM_FB_LOCATION) return 0x00F400F4u;
    if (reg == R3D_CONFIG_MEMSIZE) return 16u << 20;
    if (reg == R3D_GRBM_STATUS) return 0;
    if (reg == R3D_SCRATCH_REG0) {     /* obey the ring's last command only */
        uint32_t end = now->file[R3D_CP_RB_WPTR / 4];
        if (end > 16 && now->memory[end - 14] == 0xDEADBEEFu) return 0xDEADBEEFu;
    }
    return now->file[reg / 4];
}
static void our_write(void *c, uint32_t reg, uint32_t value)
{
    (void)c;
    if (reg == R3D_MM_INDEX) { pair_index = value; return; }
    if (reg == R3D_MM_DATA) reg = pair_index;
    /* Our tables and ring are in video memory; Linux has its ring elsewhere. */
    if (reg != R3D_HDP_MEM_COHERENCY_FLUSH) put(reg, value);
}
static void our_wait(void *c, uint32_t us) { (void)c; (void)us; }

static void run_ours(char **files)
{
    static struct r3d_device ours;
    struct r3d_setup s;
    struct r3d_io io = {0, 0x20000, our_read, our_write, our_wait};
    memset(&s, 0, sizeof(s));
    s.id.vendor = 0x1002;
    s.id.device = 0x9644;
    s.id.class_code = 3;
    s.permits = R3D_PERMIT_ALL;
    s.reserve = now->memory;
    s.pfp.data = firmware(files[0])->data;
    s.pfp.size = R3D_PFP_WORDS * 4;
    s.me.data = firmware(files[1])->data;
    s.me.size = R3D_ME_WORDS * 4;
    s.rlc.data = firmware(files[2])->data;
    s.rlc.size = R3D_RLC_WORDS * 4;
    if (r3d_start(&ours, &io, &s) != R3D_OK) {
        printf("FAIL our start-up stopped: fault %d\n", ours.fault);
        exit(1);
    }
}

static void fresh(uint32_t start)
{
    int i;
    memset(&linux_run, 0, sizeof(linux_run));
    memset(&our_run, 0, sizeof(our_run));
    for (i = 0; i < (int)(REG_SPACE / 4); ++i)
        linux_run.file[i] = our_run.file[i] = start ? (uint32_t)i * 2654435761u ^ start : 0;
    for (i = 0; i < (int)R3D_RING_WORDS; ++i) linux_run.memory[i] = 0x80000000u;
}

static int by_register(const void *a, const void *b)
{
    const struct entry *x = a, *y = b;
    return x->reg != y->reg ? (x->reg < y->reg ? -1 : 1) : x->part - y->part;
}

int main(int argc, char **argv)
{
    static const uint32_t starts[] = {0, 0xFFFFFFFFu, 0x12345678u};
    static const char *const parts[] = {"", "recommended values", "chip setup",
        "power and interrupts", "command engine", "memory path", "page tables"};
    unsigned t;
    int i, j, bad = 0, all = 0, missing = 0;
    if (argc != 4 && argc != 5) return 2;
    if (argc == 5) {
        fresh(0);
        now = &our_run;
        run_ours(argv + 1);
        now = &linux_run;
        run_linux(argv + 1, 1);
        qsort(now->e, (size_t)now->n, sizeof(*now->e), by_register);
        for (i = 0; i < now->n; ++i) {
            int have = now->e[i].reg == R3D_HDP_MEM_COHERENCY_FLUSH; /* see our_write() */
            if (i && now->e[i].reg == now->e[i - 1].reg) continue;
            for (j = 0; j < our_run.n && !have; ++j) have = our_run.e[j].reg == now->e[i].reg;
            ++all;
            if (have) continue;
            ++missing;
            printf("missing %05X  %s\n", now->e[i].reg, parts[now->e[i].part]);
        }
        printf("Linux 6.12 writes %d registers; ours writes %d of them\n", all, all - missing);
        return 0;
    }
    /* Three different starting contents, so kept bits show up as well. */
    for (t = 0; t < 3; ++t) {
        fresh(starts[t]);
        now = &linux_run;
        run_linux(argv + 1, 0);
        now = &our_run;
        run_ours(argv + 1);
        if (linux_run.n != our_run.n) {
            printf("FAIL %d writes, Linux %d\n", our_run.n, linux_run.n);
            ++bad;
        }
        for (i = 0; i < our_run.n && i < linux_run.n && bad < 9; ++i)
            if (our_run.e[i].reg != linux_run.e[i].reg ||
                our_run.e[i].value != linux_run.e[i].value) {
                printf("FAIL write %d (%s): ours %05X=%08X, Linux %05X=%08X\n", i,
                       parts[linux_run.e[i].part], our_run.e[i].reg, our_run.e[i].value,
                       linux_run.e[i].reg, linux_run.e[i].value);
                ++bad;
            }
        for (i = 0; i < (int)(R3D_RESERVE / 4) && bad < 9; ++i)
            if (our_run.memory[i] != linux_run.memory[i]) {
                printf("FAIL memory word %05X: ours %08X, Linux %08X\n", i * 4,
                       our_run.memory[i], linux_run.memory[i]);
                ++bad;
            }
    }
    printf("%s: %d register writes and %u KB of tables and commands match Linux 6.12, "
           "from 3 starting states\n", bad ? "FAIL" : "PASS", our_run.n, R3D_AT_SHADERS / 1024);
    return bad != 0;
}
