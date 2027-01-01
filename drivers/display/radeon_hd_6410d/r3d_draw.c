#include "r3d_draw.h"
#include "r3d_draw_data.h"
#include "r3d_regs.h"

#define COUNT(a)       (sizeof(a) / sizeof((a)[0]))
#define PICTURE_BYTES  (R3D_PICTURE_SIDE * R3D_PICTURE_SIDE * 4)
#define CORNERS        3u
#define CORNER_BYTES   16u           /* x, y, s, t */
#define AT_PIXELS      (R3D_AT_SHADERS + 256u) /* the pixel program */
#define AT_CORNERS     (R3D_AT_SHADERS + 512u)
#define AT_DONE        (R3D_AT_REPLY + 3072u)  /* as in Linux */
#define DONE           0x454E4F44uL
#define BLANK          0x5AA5C33CuL
#define SIDE_AS_FLOAT  0x42800000uL  /* 64.0; drivers must not use the FPU */
#define PARTS          ((R3D_RESERVE - R3D_AT_SOURCE) / 4)

/* Compile-time checks: the corners and the reserve follow these sizes. */
typedef char whp_side_is_64[R3D_PICTURE_SIDE == 64 ? 1 : -1];
typedef char whp_picture_fits[R3D_AT_SOURCE + PICTURE_BYTES <= R3D_AT_BLANK &&
                              R3D_AT_TARGET + PICTURE_BYTES < R3D_RESERVE ? 1 : -1];

uint32_t r3d_test_pixel(uint32_t index)
{
    return (index + 1) * 0x9E3779B1uL;
}

/* What word "index" from R3D_AT_SOURCE on must hold before or after drawing. */
static uint32_t expected(uint32_t index, int drawn)
{
    const uint32_t target = (R3D_AT_TARGET - R3D_AT_SOURCE) / 4;
    if (index < PICTURE_BYTES / 4) return r3d_test_pixel(index);
    if (drawn && index >= target && index - target < PICTURE_BYTES / 4)
        return r3d_test_pixel(index - target);
    return BLANK;
}

static void lay_out(volatile uint32_t *reserve)
{
    volatile uint32_t *corner = reserve + AT_CORNERS / 4;
    unsigned i;
    for (i = 0; i < COUNT(r3d_corner_program); ++i)
        reserve[R3D_AT_SHADERS / 4 + i] = r3d_corner_program[i];
    for (i = 0; i < COUNT(r3d_pixel_program); ++i)
        reserve[AT_PIXELS / 4 + i] = r3d_pixel_program[i];
    /* Three corners make a rectangle: top left, bottom left, bottom right. */
    for (i = 0; i < CORNERS * CORNER_BYTES / 4; ++i) corner[i] = 0;
    corner[5] = corner[7] = SIDE_AS_FLOAT;
    for (i = 8; i < 12; ++i) corner[i] = SIDE_AS_FLOAT;
    for (i = 0; i < PARTS; ++i) reserve[R3D_AT_SOURCE / 4 + i] = expected(i, 0);
    reserve[AT_DONE / 4] = 0;
}

static void words(struct r3d_ring *ring, const uint32_t *from, unsigned count)
{
    while (count--) r3d_ring_word(ring, *from++);
}

/* Announce "count" context registers; their values follow. */
static void context_regs(struct r3d_ring *ring, uint32_t reg, unsigned count)
{
    r3d_ring_word(ring, R3D_PACKET3(R3D_OP_SET_CONTEXT_REG, count));
    r3d_ring_word(ring, (reg - R3D_CONTEXT_REG_START) >> 2);
}

/* "place" and "size" in 256-byte units. */
static void sync(struct r3d_ring *ring, uint32_t caches, uint32_t size, uint32_t place)
{
    r3d_ring_word(ring, R3D_PACKET3(R3D_OP_SURFACE_SYNC, 3));
    r3d_ring_word(ring, caches);
    r3d_ring_word(ring, size);
    r3d_ring_word(ring, place);
    r3d_ring_word(ring, 10); /* how often to look */
}

static void known_state(struct r3d_device *d)
{
    struct r3d_ring *ring = &d->ring;
    words(ring, r3d_known_state, COUNT(r3d_known_state));
    r3d_queue_default_registers(ring);
}

static void shaders(struct r3d_device *d)
{
    struct r3d_ring *ring = &d->ring;
    uint32_t corner = d->place + (R3D_AT_SHADERS >> 8);
    uint32_t pixel = d->place + (AT_PIXELS >> 8);
    context_regs(ring, R3D_SQ_PGM_START_VS, 3);
    r3d_ring_word(ring, corner);
    r3d_ring_word(ring, 2);        /* uses R0 and R1 */
    r3d_ring_word(ring, 0);
    context_regs(ring, R3D_SQ_PGM_START_PS, 4);
    r3d_ring_word(ring, pixel);
    r3d_ring_word(ring, 1);        /* uses R0 */
    r3d_ring_word(ring, 0);
    r3d_ring_word(ring, 2);        /* writes one color */
    sync(ring, R3D_SYNC_SHADERS, 2, corner);
}

static void source(struct r3d_device *d, uint32_t place)
{
    struct r3d_ring *ring = &d->ring;
    const uint32_t side = R3D_PICTURE_SIDE;
    sync(ring, R3D_SYNC_TEXTURES, PICTURE_BYTES >> 8, place);
    r3d_ring_word(ring, R3D_PACKET3(R3D_OP_SET_RESOURCE, 8));
    r3d_ring_word(ring, 0);        /* picture 0 of the pixel program */
    r3d_ring_word(ring, 1uL | ((side / 8 - 1) << 6) | ((side - 1) << 18));
    r3d_ring_word(ring, (side - 1) | (R3D_LAYOUT_1D_TILED << 28));
    r3d_ring_word(ring, place);
    r3d_ring_word(ring, place);
    r3d_ring_word(ring, 0x06880000uL); /* red, green, blue, alpha in order */
    r3d_ring_word(ring, 0);
    r3d_ring_word(ring, 0);
    r3d_ring_word(ring, R3D_COLOR_8888 | (2uL << 30));
}

static void target(struct r3d_device *d, uint32_t place)
{
    struct r3d_ring *ring = &d->ring;
    const uint32_t side = R3D_PICTURE_SIDE;
    int i;
    context_regs(ring, R3D_CB_COLOR0_BASE, 15);
    r3d_ring_word(ring, place);
    r3d_ring_word(ring, side / 8 - 1);
    r3d_ring_word(ring, side * side / 64 - 1);
    r3d_ring_word(ring, 0);
    r3d_ring_word(ring, (R3D_COLOR_8888 << 2) | (R3D_LAYOUT_1D_TILED << 8) |
                        (1uL << 24));  /* 8-bit colors from the shader */
    r3d_ring_word(ring, 0);
    r3d_ring_word(ring, (side - 1) | ((side - 1) << 16));
    for (i = 0; i < 8; ++i) r3d_ring_word(ring, 0);
}

static void limits(struct r3d_device *d, uint32_t reg, uint32_t top_left)
{
    context_regs(&d->ring, reg, 2);
    r3d_ring_word(&d->ring, top_left);
    r3d_ring_word(&d->ring, R3D_PICTURE_SIDE | (R3D_PICTURE_SIDE << 16));
}

static void corners(struct r3d_device *d)
{
    struct r3d_ring *ring = &d->ring;
    uint32_t place = d->place + (AT_CORNERS >> 8);
    r3d_ring_word(ring, R3D_PACKET3(R3D_OP_SET_RESOURCE, 8));
    r3d_ring_word(ring, 0x580);    /* buffer 0 of the corner program */
    r3d_ring_word(ring, place << 8);
    r3d_ring_word(ring, CORNERS * CORNER_BYTES - 1);
    r3d_ring_word(ring, (place >> 24) | (CORNER_BYTES << 8));
    r3d_ring_word(ring, 0x00003440uL); /* x, y, z, w in order */
    r3d_ring_word(ring, 0);
    r3d_ring_word(ring, 0);
    r3d_ring_word(ring, 0);
    r3d_ring_word(ring, 3uL << 30);
    sync(ring, R3D_SYNC_TEXTURES, 1, place);
}

static void draw(struct r3d_device *d)
{
    struct r3d_ring *ring = &d->ring;
    r3d_ring_config_reg(ring, R3D_VGT_PRIMITIVE_TYPE, R3D_PRIMITIVE_RECTANGLE);
    r3d_ring_word(ring, R3D_PACKET3(R3D_OP_INDEX_TYPE, 0));
    r3d_ring_word(ring, 0);
    r3d_ring_word(ring, R3D_PACKET3(R3D_OP_NUM_INSTANCES, 0));
    r3d_ring_word(ring, 1);
    r3d_ring_word(ring, R3D_PACKET3(R3D_OP_DRAW_INDEX_AUTO, 1));
    r3d_ring_word(ring, CORNERS);
    r3d_ring_word(ring, R3D_DRAW_COUNTED);
}

/* As r600_fence_ring_emit(), but without an interrupt: once every pixel has
 * reached memory, the engine writes DONE. */
static void finish(struct r3d_device *d)
{
    struct r3d_ring *ring = &d->ring;
    uint32_t place = d->place + (AT_DONE >> 8);
    sync(ring, R3D_SYNC_ALL | R3D_SYNC_SHADERS | R3D_SYNC_TEXTURES | R3D_SYNC_VERTICES,
         0xFFFFFFFFuL, 0);
    r3d_ring_word(ring, R3D_PACKET3(R3D_OP_EVENT_WRITE_EOP, 4));
    r3d_ring_word(ring, R3D_EOP_FLUSH_ALL);
    r3d_ring_word(ring, place << 8);
    r3d_ring_word(ring, (place >> 24) | R3D_EOP_ONE_WORD);
    r3d_ring_word(ring, DONE);
    r3d_ring_word(ring, 0);
}

/* Same order as the rectangle copy in Linux 3.10. */
static int queue_all(struct r3d_device *d)
{
    uint32_t to = d->place + (R3D_AT_TARGET >> 8);
    if (!r3d_ring_begin(&d->ring, 512, r3d_read(d, R3D_CP_RB_RPTR))) return 0;
    known_state(d);
    shaders(d);
    source(d, d->place + (R3D_AT_SOURCE >> 8));
    target(d, to);
    limits(d, R3D_PA_SC_SCREEN_SCISSOR_TL, 0);
    limits(d, R3D_PA_SC_GENERIC_SCISSOR_TL, 1uL << 31); /* no window offset */
    limits(d, R3D_PA_SC_WINDOW_SCISSOR_TL, 1uL << 31);
    corners(d);
    draw(d);
    sync(&d->ring, R3D_SYNC_COLOR | R3D_SYNC_TARGET_0, PICTURE_BYTES >> 8, to);
    finish(d);
    return 1;
}

static int finished(struct r3d_device *d)
{
    uint32_t tries;
    for (tries = 0; tries < 100000uL; ++tries) {
        /* Linux does this too before the processor reads what was drawn. */
        r3d_write(d, R3D_HDP_MEM_COHERENCY_FLUSH, 1);
        if (d->reserve[AT_DONE / 4] == DONE) return 1;
        d->io.wait_us(d->io.context, 1);
    }
    return 0;
}

/* Source, blank space, target, blank space. */
static enum r3d_fault check_pixels(volatile uint32_t *reserve)
{
    const uint32_t first = (R3D_AT_TARGET - R3D_AT_SOURCE) / 4;
    enum r3d_fault fault = R3D_OK;
    uint32_t i;
    for (i = 0; i < PARTS; ++i) {
        if (reserve[R3D_AT_SOURCE / 4 + i] == expected(i, 1)) continue;
        if (i < first || i - first >= PICTURE_BYTES / 4) return R3D_FAULT_STRAY_PIXELS;
        fault = R3D_FAULT_PIXELS;
    }
    return fault;
}

enum r3d_fault r3d_draw_test(struct r3d_device *d)
{
    enum r3d_fault fault;
    if (!d || d->stage != R3D_COMMANDS_RUN) return R3D_FAULT_BAD_CALL;
    /* Every address here is video memory. Page tables would change them. */
    if (r3d_read(d, R3D_VM_CONTEXT0_CNTL) & 1) {
        fault = R3D_FAULT_PAGE_TABLES;
    } else {
        lay_out(d->reserve);
        if (!queue_all(d) || !r3d_submit(d)) fault = R3D_FAULT_BAD_CALL;
        else if (!finished(d)) fault = R3D_FAULT_TIMEOUT;
        else fault = check_pixels(d->reserve);
    }
    if (fault == R3D_OK) d->stage = R3D_RECTANGLE_TESTED;
    else r3d_stop(d);
    d->fault = fault;
    return fault;
}
