#include "r3d_start.h"
#include "r3d_regs.h"
#include "whp_bytes.h"

#define ALL_ONES 0xFFFFFFFFuL

uint32_t r3d_read(struct r3d_device *d, uint32_t reg)
{
    if (reg < d->io.window) return d->io.read(d->io.context, reg);
    d->io.write(d->io.context, R3D_MM_INDEX, reg);
    return d->io.read(d->io.context, R3D_MM_DATA);
}

void r3d_write(struct r3d_device *d, uint32_t reg, uint32_t value)
{
    if (reg < d->io.window) {
        d->io.write(d->io.context, reg, value);
        return;
    }
    d->io.write(d->io.context, R3D_MM_INDEX, reg);
    d->io.write(d->io.context, R3D_MM_DATA, value);
}

#define rd r3d_read
#define wr r3d_write

/* AMD's firmware files hold big-endian words. */
void r3d_load(struct r3d_device *d, uint32_t reg, const struct r3d_file *file)
{
    uint32_t i;
    for (i = 0; i < file->size; i += 4) wr(d, reg, whp_be32(file->data + i));
}

/* CRC-32 as used by ZIP. */
static uint32_t crc32(const uint8_t *data, uint32_t size)
{
    uint32_t crc = ALL_ONES;
    int bit;
    while (size--) {
        crc ^= *data++;
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320uL : 0);
    }
    return crc ^ ALL_ONES;
}

static int file_ok(const struct r3d_file *file, uint32_t words, uint32_t crc)
{
    return file->data && file->size == words * 4 &&
           crc32(file->data, file->size) == crc;
}

/* Reads only. On success *place is the ring's address in 256-byte units. */
static enum r3d_fault check_all(struct r3d_device *d, const struct r3d_setup *s,
                                uint32_t *place)
{
    uint32_t location, base, top, size;
    if ((s->permits & R3D_PERMIT_ALL) != R3D_PERMIT_ALL)
        return R3D_FAULT_NOT_PERMITTED;
    if (whp_r6410d_identify(&s->id) == WHP_R6410D_NO_MATCH)
        return R3D_FAULT_WRONG_CHIP;
    /* The reviewed linux-firmware files; see documentation/radeon-3d.md. */
    if (!file_ok(&s->pfp, R3D_PFP_WORDS, 0xC9A5B236uL) ||
        !file_ok(&s->me, R3D_ME_WORDS, 0xF28315C3uL) ||
        !file_ok(&s->rlc, R3D_RLC_WORDS, 0x2BC9BA35uL))
        return R3D_FAULT_FIRMWARE;

    location = rd(d, R3D_MC_VM_FB_LOCATION);
    size = rd(d, R3D_CONFIG_MEMSIZE);
    if (rd(d, R3D_GRBM_STATUS) == ALL_ONES || location == ALL_ONES ||
        size == ALL_ONES)
        return R3D_FAULT_NO_ANSWER;
    base = location & 0xFFFF;
    top = location >> 16;
    if (!size || top < base || ((size - 1) >> 24) > top - base)
        return R3D_FAULT_MEMORY_LAYOUT;
    if ((s->reserve_offset & 0xFFF) || s->reserve_offset < s->picture_bytes ||
        size < R3D_RESERVE || s->reserve_offset > size - R3D_RESERVE)
        return R3D_FAULT_RING_PLACE;
    *place = (base << 16) + (s->reserve_offset >> 8);
    /* The power controller's list gives one upper address for all of it. */
    if (*place >> 24 != (*place + (R3D_RESERVE >> 8) - 1) >> 24)
        return R3D_FAULT_RING_PLACE;
    return R3D_OK;
}

static int ring_memory_ok(volatile uint32_t *words)
{
    uint32_t i;
    for (i = 0; i < R3D_RING_WORDS; ++i) words[i] = R3D_PACKET_PAD | i;
    for (i = 0; i < R3D_RING_WORDS; ++i)
        if (words[i] != (R3D_PACKET_PAD | i)) return 0;
    for (i = 0; i < R3D_RING_WORDS; ++i) words[i] = R3D_PACKET_PAD;
    return 1;
}

static void halt(struct r3d_device *d)
{
    wr(d, R3D_CP_ME_CNTL, R3D_CP_HALT);
    wr(d, R3D_SCRATCH_UMSK, 0);
}

/* Same order as Linux 6.12 evergreen_cp_load_microcode(). */
static void load_firmware(struct r3d_device *d, const struct r3d_setup *s)
{
    halt(d);
    wr(d, R3D_CP_RB_CNTL, R3D_RB_NO_UPDATE | (15uL << 8) | 3);
    wr(d, R3D_CP_PFP_UCODE_ADDR, 0);
    r3d_load(d, R3D_CP_PFP_UCODE_DATA, &s->pfp);
    wr(d, R3D_CP_PFP_UCODE_ADDR, 0);
    wr(d, R3D_CP_ME_RAM_WADDR, 0);
    r3d_load(d, R3D_CP_ME_RAM_DATA, &s->me);
    wr(d, R3D_CP_PFP_UCODE_ADDR, 0);
    wr(d, R3D_CP_ME_RAM_WADDR, 0);
    wr(d, R3D_CP_ME_RAM_RADDR, 0);
}

/* Same order as evergreen_cp_resume(), without memory write-back. */
static void set_up_ring(struct r3d_device *d, uint32_t place)
{
    uint32_t control = (9uL << 8) | 13; /* 4 KB blocks, 64 KB ring */
    uint32_t reply = place + (R3D_AT_REPLY >> 8);
    wr(d, R3D_GRBM_SOFT_RESET, R3D_SOFT_RESET_FOR_CP);
    rd(d, R3D_GRBM_SOFT_RESET);
    d->io.wait_us(d->io.context, 15000);
    wr(d, R3D_GRBM_SOFT_RESET, 0);
    rd(d, R3D_GRBM_SOFT_RESET);
    wr(d, R3D_CP_RB_CNTL, control);
    wr(d, R3D_CP_SEM_WAIT_TIMER, 0);
    wr(d, R3D_CP_SEM_INCOMPLETE_TIMER_CNTL, 0);
    wr(d, R3D_CP_RB_WPTR_DELAY, 0);
    wr(d, R3D_CP_RB_CNTL, control | R3D_RB_RPTR_WR_ENA);
    wr(d, R3D_CP_RB_RPTR_WR, 0);
    wr(d, R3D_CP_RB_WPTR, 0);
    wr(d, R3D_CP_RB_RPTR_ADDR, (reply << 8) + 1024);
    wr(d, R3D_CP_RB_RPTR_ADDR_HI, reply >> 24);
    wr(d, R3D_SCRATCH_ADDR, reply);
    wr(d, R3D_SCRATCH_UMSK, 0);
    d->io.wait_us(d->io.context, 1000);
    wr(d, R3D_CP_RB_CNTL, control | R3D_RB_NO_UPDATE);
    wr(d, R3D_CP_RB_BASE, place);
    wr(d, R3D_CP_DEBUG, R3D_CP_DEBUG_START);
}

int r3d_submit(struct r3d_device *d)
{
    uint32_t last;
    if (!r3d_ring_end(&d->ring)) return 0;
    /* Reading back pushes the CPU's last writes out before the engine looks. */
    last = (d->ring.write - 1) & (d->ring.count - 1);
    (void)d->ring.words[last];
    wr(d, R3D_HDP_MEM_COHERENCY_FLUSH, 1);
    wr(d, R3D_CP_RB_WPTR, d->ring.write);
    rd(d, R3D_CP_RB_WPTR);
    return 1;
}

/* First commands: initialize, set the drawing defaults, then change a test
 * register through the ring. */
static enum r3d_fault self_test(struct r3d_device *d)
{
    uint32_t tries;
    if (!r3d_ring_begin(&d->ring, 7, 0)) return R3D_FAULT_BAD_CALL;
    r3d_ring_word(&d->ring, R3D_PACKET3(R3D_OP_ME_INITIALIZE, 5));
    r3d_ring_word(&d->ring, 1);
    r3d_ring_word(&d->ring, 0);
    r3d_ring_word(&d->ring, R3D_HW_CONTEXTS - 1);
    r3d_ring_word(&d->ring, R3D_ME_DEVICE_ID_1);
    r3d_ring_word(&d->ring, 0);
    r3d_ring_word(&d->ring, 0);
    if (!r3d_submit(d)) return R3D_FAULT_BAD_CALL;
    wr(d, R3D_CP_ME_CNTL, R3D_CP_RUN);
    if (!r3d_queue_drawing_defaults(d) || !r3d_submit(d)) return R3D_FAULT_BAD_CALL;

    wr(d, R3D_SCRATCH_REG0, 0xCAFEDEADuL);
    if (rd(d, R3D_SCRATCH_REG0) != 0xCAFEDEADuL) return R3D_FAULT_SCRATCH;
    if (!r3d_ring_begin(&d->ring, 3, 0)) return R3D_FAULT_BAD_CALL;
    r3d_ring_config_reg(&d->ring, R3D_SCRATCH_REG0, 0xDEADBEEFuL);
    if (!r3d_submit(d)) return R3D_FAULT_BAD_CALL;
    for (tries = 0; tries < 100000uL; ++tries) {
        if (rd(d, R3D_SCRATCH_REG0) == 0xDEADBEEFuL) return R3D_OK;
        d->io.wait_us(d->io.context, 1);
    }
    return R3D_FAULT_TIMEOUT;
}

enum r3d_fault r3d_start(struct r3d_device *d, const struct r3d_io *io,
                         const struct r3d_setup *s)
{
    uint32_t place = 0;
    if (!d) return R3D_FAULT_BAD_CALL;
    d->stage = R3D_OFF;
    d->fault = R3D_FAULT_BAD_CALL;
    if (!io || !io->read || !io->write || !io->wait_us || !s) return d->fault;
    /* Linux counts on at least 64 KB; r3d_read() cannot work with less. */
    if (io->window < 0x10000uL) return d->fault;
    d->io = *io;
    if (!r3d_ring_init(&d->ring, s->reserve, R3D_RING_WORDS)) return d->fault;
    d->fault = check_all(d, s, &place);
    if (d->fault != R3D_OK) return d->fault;
    d->reserve = s->reserve;
    d->place = place;
    if (!ring_memory_ok(s->reserve)) return d->fault = R3D_FAULT_RING_MEMORY;

    r3d_chip_set_up(d);
    r3d_power_set_up(d, s->reserve, place, &s->rlc);
    load_firmware(d, s);
    set_up_ring(d, place);
    d->fault = self_test(d);
    if (d->fault == R3D_OK) d->stage = R3D_COMMANDS_RUN;
    else halt(d);
    return d->fault;
}

void r3d_stop(struct r3d_device *d)
{
    if (d->stage != R3D_OFF) halt(d);
    d->stage = R3D_OFF;
}

int r3d_may_report_direct3d(const struct r3d_device *d)
{
    return d && d->fault == R3D_OK && d->stage == R3D_DRAWING_TESTED;
}
