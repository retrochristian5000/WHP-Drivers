/* The registers around the command engine: recommended values, chip limits,
 * interrupts and the power controller (RLC). Same order as Linux 6.12. */
#include "r3d_start.h"
#include "r3d_regs.h"
#include "r3d_tables.h"

#define COUNT(table) (sizeof(table) / sizeof((table)[0]))
#define CHANGE_ALL(d, table) change_all((d), (table), (unsigned)COUNT(table))

static void change_all(struct r3d_device *d, const struct r3d_change *c, unsigned count)
{
    for (; count; --count, ++c) {
        uint32_t old = c->bits == 0xFFFFFFFFuL ? 0 : r3d_read(d, c->reg);
        r3d_write(d, c->reg, (old & ~c->bits) | c->value);
    }
}

static void clear_range(struct r3d_device *d, uint32_t from, uint32_t to)
{
    for (; from < to; from += 4) r3d_write(d, from, 0);
}

/* evergreen_init_golden_registers(), then evergreen_gpu_init(). */
void r3d_chip_set_up(struct r3d_device *d)
{
    unsigned surface;
    CHANGE_ALL(d, r3d_recommended);
    for (surface = 0; surface < 32; ++surface) {
        uint32_t at = R3D_HDP_SURFACE_FIRST + surface * R3D_HDP_SURFACE_STEP;
        clear_range(d, at, at + 5 * 4);
    }
    CHANGE_ALL(d, r3d_chip_setup);
    clear_range(d, R3D_SQ_CONST_SIZES_A, R3D_SQ_CONST_SIZES_A_END);
    clear_range(d, R3D_SQ_CONST_SIZES_B, R3D_SQ_CONST_SIZES_B_END);
    CHANGE_ALL(d, r3d_chip_finish);
    d->io.wait_us(d->io.context, 50);
}

/* Two register numbers share a word; room to save both values follows. A zero
 * word ends the list. */
static void write_saved_list(volatile uint32_t *to)
{
    unsigned i, count = (unsigned)COUNT(r3d_saved_registers);
    for (i = 0; i < 4096 / 4; ++i) to[i] = 0;
    for (i = 0; i < count; i += 2) {
        uint32_t pair = r3d_saved_registers[i] >> 2;
        if (i + 1 < count) pair |= (uint32_t)(r3d_saved_registers[i + 1] >> 2) << 16;
        to[i / 2 * 3] = pair;
    }
}

/* A header of (address, register, byte count) entries, then all values. */
static void write_clear_state(volatile uint32_t *to, uint32_t place)
{
    const uint32_t *block;
    uint32_t blocks = 0, header = 0, values, low, i;
    for (block = r3d_clear_state; block[0]; block += 2 + block[0]) ++blocks;
    values = 3 * blocks + 2;
    low = (place << 8) + values * 4;
    to[header++] = place >> 24; /* one 4 GB area holds all of it */
    for (block = r3d_clear_state; block[0]; block += 2 + block[0]) {
        to[header++] = low;
        to[header++] = block[1];
        to[header++] = 0x08000000uL | (block[0] * 4);
        for (i = 0; i < block[0]; ++i) to[values++] = block[2 + i];
        low += block[0] * 4;
    }
    to[header] = R3D_RLC_CLEAR_STATE_END;
}

/* r600_irq_init() without its queue: this skeleton asks, it is never told.
 * Then sumo_rlc_init() and evergreen_rlc_resume(). */
void r3d_power_set_up(struct r3d_device *d, volatile uint32_t *reserve,
                      uint32_t place, const struct r3d_file *rlc)
{
    struct r3d_file word;
    uint32_t i;
    write_saved_list(reserve + R3D_AT_SAVED / 4);
    write_clear_state(reserve + R3D_AT_CLEAR / 4, place + (R3D_AT_CLEAR >> 8));
    (void)reserve[R3D_RESERVE / 4 - 1]; /* push the writes out, as r3d_submit() */
    r3d_write(d, R3D_HDP_MEM_COHERENCY_FLUSH, 1);

    CHANGE_ALL(d, r3d_interrupt_queue_off);
    r3d_write(d, R3D_RLC_CNTL, 0);
    r3d_write(d, R3D_RLC_HB_CNTL, 0);
    r3d_write(d, R3D_RLC_HB_WPTR_LSB_ADDR, 0);
    r3d_write(d, R3D_RLC_HB_WPTR_MSB_ADDR, 0);
    r3d_write(d, R3D_RLC_SAVE_RESTORE_BASE, place + (R3D_AT_SAVED >> 8));
    r3d_write(d, R3D_RLC_CLEAR_STATE_BASE, place + (R3D_AT_CLEAR >> 8));
    r3d_write(d, R3D_RLC_MC_CNTL, 0);
    r3d_write(d, R3D_RLC_UCODE_CNTL, 0);
    word.size = 4;
    for (i = 0; i < R3D_RLC_WORDS; ++i) { /* this one wants every address */
        r3d_write(d, R3D_RLC_UCODE_ADDR, i);
        word.data = rlc->data + 4 * i;
        r3d_load(d, R3D_RLC_UCODE_DATA, &word);
    }
    r3d_write(d, R3D_RLC_UCODE_ADDR, 0);
    r3d_write(d, R3D_RLC_CNTL, R3D_RLC_RUN);
    CHANGE_ALL(d, r3d_interrupt_sources_off);
}

/* Queues only; the caller submits. */
int r3d_queue_drawing_defaults(struct r3d_device *d)
{
    unsigned i;
    if (!r3d_ring_begin(&d->ring, (uint32_t)COUNT(r3d_drawing_defaults), 0)) return 0;
    for (i = 0; i < COUNT(r3d_drawing_defaults); ++i)
        r3d_ring_word(&d->ring, r3d_drawing_defaults[i]);
    return 1;
}

/* The defaults stand between two markers of two words each. */
void r3d_queue_default_registers(struct r3d_ring *ring)
{
    unsigned i = 2;
    while (r3d_drawing_defaults[i] != R3D_PACKET3(R3D_OP_PREAMBLE, 0))
        r3d_ring_word(ring, r3d_drawing_defaults[i++]);
}
