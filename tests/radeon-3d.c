/* Radeon HD 6410D 3D skeleton against a small simulated command processor.
 *
 * The simulation decodes packets by itself and only obeys a correct start-up
 * order. It shows the skeleton is consistent, not that a real Radeon works. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r3d_draw.h"
#include "r3d_regs.h"
#include "r3d_start.h"

#define VRAM_BYTES   (1024u * 1024)
#define RING_OFFSET  0x80000u
#define FB_BASE      0x00F4u        /* 16 MB units, as the BIOS would leave it */

enum fault_kind { HEALTHY, DEAD, HUNG, BAD_SCRATCH, WRONG_SPOT };

static uint32_t reg[0x10000];
static uint32_t window, pair_index;
static uint32_t vram[VRAM_BYTES / 4];
static uint32_t loaded[3][2048], loaded_count[3], cursor[3], engine_read;
static int in_reset, was_reset, initialized, writes, waits, bad_packets;
static int past_window, power_ran_first, context_writes, defaults_done;
static enum fault_kind kind;
static uint8_t pfp[R3D_PFP_WORDS * 4], me[R3D_ME_WORDS * 4], rlc[R3D_RLC_WORDS * 4];
static int failures, checks;

static void check(int ok, const char *what)
{
    ++checks;
    if (!ok) { ++failures; printf("FAIL %s\n", what); }
}

#include "radeon-3d-draw.h"

static int firmware_right(void)
{
    static const uint32_t words[3] = {R3D_PFP_WORDS, R3D_ME_WORDS, R3D_RLC_WORDS};
    const uint8_t *files[3];
    uint32_t i;
    int part;
    files[0] = pfp;
    files[1] = me;
    files[2] = rlc;
    for (part = 0; part < 3; ++part) {
        const uint8_t *f = files[part];
        if (loaded_count[part] != words[part]) return 0;
        for (i = 0; i < words[part]; ++i, f += 4)
            if (loaded[part][i] != (((uint32_t)f[0] << 24) | ((uint32_t)f[1] << 16) |
                                    ((uint32_t)f[2] << 8) | f[3])) return 0;
    }
    return 1;
}

/* Read the two tables the way the power controller would. */
static int tables_right(void)
{
    const uint32_t *saved = vram + (reg[0x3F10 / 4] - (FB_BASE << 16)) * 64;
    const uint32_t *clear = vram + (reg[0x3F20 / 4] - (FB_BASE << 16)) * 64;
    uint32_t i, blocks = 0, values = 0;
    for (i = 0; saved[i]; i += 3)
        if (saved[i + 1] || saved[i + 2] || i > 300) return 0;
    if (i != 41 * 3 || clear[0] != FB_BASE >> 8) return 0;
    for (i = 1; clear[i] != 1; i += 3, ++blocks) {
        uint32_t bytes = clear[i + 2] & 0xFFFFFF, at = clear[i] - (FB_BASE << 24);
        if (blocks > 20 || clear[i + 2] >> 24 != 8 || clear[i + 1] < 0x28000 ||
            at + bytes > RING_OFFSET + R3D_RESERVE) return 0;
        values += bytes / 4;
    }
    return blocks == 9 && values == 1003;
}

static void config_register(uint32_t index, uint32_t value)
{
    reg[(0x8000 + index * 4 + (kind == WRONG_SPOT ? 4 : 0)) / 4] = value;
    if (index == (0x8958 - 0x8000) / 4) state.primitive = value;
}

static void run_engine(void)
{
    uint32_t size = 2u << (reg[R3D_CP_RB_CNTL / 4] & 63);
    uint32_t at = reg[R3D_CP_RB_BASE / 4] - (FB_BASE << 16);
    const uint32_t *ring = vram + at * 64;
    if (kind == HUNG || !was_reset || in_reset || !firmware_right() ||
        (reg[R3D_CP_ME_CNTL / 4] & R3D_CP_HALT)) return;
    if (at * 256 + size * 4 > VRAM_BYTES || reg[R3D_CP_RB_WPTR / 4] >= size) {
        ++bad_packets;
        return;
    }
    while (engine_read != reg[R3D_CP_RB_WPTR / 4] && !bad_packets) {
        uint32_t head = ring[engine_read], body, op, i, word[128];
        engine_read = (engine_read + 1) % size;
        if (head >> 30 == 2) continue;
        body = ((head >> 16) & 0x3FFF) + 1;
        op = (head >> 8) & 0xFF;
        if (head >> 30 != 3 || body > 128) { ++bad_packets; return; }
        for (i = 0; i < body; ++i) {
            word[i] = ring[engine_read];
            engine_read = (engine_read + 1) % size;
        }
        if (op == 0x44 && body == 6 && word[0] == 1 && word[2] == 3 && word[3] == 0x10000)
            initialized = 1;
        else if (op == 0x68 && body == 2 && initialized)
            config_register(word[0], word[1]);
        else if (op == 0x68 && initialized && word[0] + body - 1 <= 0xB00)
            for (i = 1; i < body; ++i) config_register(word[0] + i - 1, word[i]);
        else if (!initialized)
            ++bad_packets;
        else {
            if (op == 0x69) context_writes += (int)body - 1;
            if (op == 0x12) defaults_done = 1;
            if (!drawing_command(op, word, body)) ++bad_packets;
        }
    }
    reg[R3D_CP_RB_RPTR / 4] = engine_read;
}

static uint32_t sim_read(void *context, uint32_t at)
{
    (void)context;
    if (kind == DEAD) return 0xFFFFFFFFu;
    if (at >= window) { ++past_window; return 0; }
    if (at == R3D_MM_DATA) at = pair_index;
    if (at == R3D_SCRATCH_REG0 && kind == BAD_SCRATCH) return 0;
    return reg[at / 4];
}

static void sim_write(void *context, uint32_t at, uint32_t value)
{
    int part = at == R3D_CP_ME_RAM_DATA;
    (void)context;
    ++writes;
    if (at >= window) { ++past_window; return; }
    if (at == R3D_MM_INDEX) { pair_index = value; return; }
    if (at == R3D_MM_DATA) at = pair_index;
    if (at / 4 >= 0x10000) { ++bad_packets; return; }
    if (at == R3D_RLC_UCODE_DATA) {
        if (reg[R3D_RLC_CNTL / 4] || reg[R3D_RLC_UCODE_ADDR / 4] >= 2048) ++bad_packets;
        else { loaded[2][reg[R3D_RLC_UCODE_ADDR / 4]] = value; ++loaded_count[2]; }
        return;
    }
    if (at == R3D_CP_PFP_UCODE_DATA || at == R3D_CP_ME_RAM_DATA) {
        /* Loading while the engine runs would corrupt it. */
        if (!(reg[R3D_CP_ME_CNTL / 4] & R3D_CP_HALT) || cursor[part] >= 2048) ++bad_packets;
        else { loaded[part][cursor[part]++] = value; loaded_count[part] = cursor[part]; }
        return;
    }
    reg[at / 4] = value;
    if (at == R3D_RLC_CNTL && value == R3D_RLC_RUN)
        power_ran_first = !loaded_count[0] && loaded_count[2] == R3D_RLC_WORDS && tables_right();
    if (at == R3D_CP_PFP_UCODE_ADDR) cursor[0] = value;
    if (at == R3D_CP_ME_RAM_WADDR) cursor[1] = value;
    if (at == R3D_GRBM_SOFT_RESET) {
        if (in_reset && !value && waits >= 15000) was_reset = 1;
        in_reset = value != 0;
        waits = 0;
    }
    if (at == R3D_CP_RB_RPTR_WR && (reg[R3D_CP_RB_CNTL / 4] & R3D_RB_RPTR_WR_ENA))
        engine_read = value;
    if (at == R3D_HDP_MEM_COHERENCY_FLUSH && state.done) {
        *state.done = state.done_value;
        state.done = 0;
    }
    if (at == R3D_CP_ME_CNTL || at == R3D_CP_RB_WPTR) run_engine();
}

static void sim_wait(void *context, uint32_t microseconds)
{
    (void)context;
    waits += (int)microseconds;
}

static uint32_t crc_step(uint32_t crc)
{
    int bit;
    for (bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320u : 0);
    return crc;
}

/* AMD's firmware is not in this repo. Fill a file with made-up data, then pick
 * its last four bytes so that it has the checksum the driver expects. */
static void make_file(uint8_t *data, uint32_t size, uint32_t wanted)
{
    uint32_t table[256], crc = 0xFFFFFFFFu, back = wanted ^ 0xFFFFFFFFu, i;
    int n, j;
    for (i = 0; i < 256; ++i) table[i] = crc_step(i);
    for (i = 0; i < size - 4; ++i) {
        data[i] = (uint8_t)(i * 37 + (i >> 7));
        crc = (crc >> 8) ^ table[(crc ^ data[i]) & 0xFF];
    }
    for (n = 0; n < 4; ++n) {
        for (j = 0; table[j] >> 24 != back >> 24; ++j) {}
        back = ((back ^ table[j]) << 8) | (uint32_t)j;
    }
    back ^= crc;
    for (n = 0; n < 4; ++n) data[size - 4 + (uint32_t)n] = (uint8_t)(back >> (8 * n));
}

static struct r3d_io io = {0, 0, sim_read, sim_write, sim_wait};

static struct r3d_setup fresh(void)
{
    struct r3d_setup s;
    memset(&s, 0, sizeof(s));
    memset(reg, 0, sizeof(reg));
    memset(vram, 0xA5, sizeof(vram));
    memset(loaded_count, 0, sizeof(loaded_count));
    memset(cursor, 0, sizeof(cursor));
    memset(&state, 0x5A, sizeof(state)); /* nothing useful is there by luck */
    state.fresh = state.recording = state.pending_count = drawings = 0;
    state.done = 0;
    trouble = NO_TROUBLE;
    refusal = "";
    engine_read = 77;
    in_reset = was_reset = initialized = writes = waits = bad_packets = 0;
    past_window = power_ran_first = context_writes = defaults_done = 0;
    window = 0x20000;
    /* As if something ran before us. */
    reg[R3D_RLC_CNTL / 4] = R3D_RLC_RUN;
    reg[0x3E18 / 4] = reg[0x6B40 / 4] = 1; /* interrupts on */
    reg[0x9058 / 4] = 0x80000081u;         /* SX_DEBUG_1 */
    kind = HEALTHY;
    reg[R3D_MC_VM_FB_LOCATION / 4] = (FB_BASE << 16) | FB_BASE;
    reg[R3D_CONFIG_MEMSIZE / 4] = VRAM_BYTES;
    s.id.vendor = 0x1002;
    s.id.device = 0x9644;
    s.id.class_code = 3;
    s.permits = R3D_PERMIT_ALL;
    s.reserve = vram + RING_OFFSET / 4;
    s.reserve_offset = RING_OFFSET;
    s.picture_bytes = 640 * 480 * 1;
    s.pfp.data = pfp;
    s.pfp.size = sizeof(pfp);
    s.me.data = me;
    s.me.size = sizeof(me);
    s.rlc.data = rlc;
    s.rlc.size = sizeof(rlc);
    io.window = window;
    return s;
}

static struct r3d_device device;

static void refused(struct r3d_setup *s, enum r3d_fault wanted, const char *what)
{
    check(r3d_start(&device, &io, s) == wanted, what);
    check(!writes && device.stage == R3D_OFF, "a refusal wrote a register");
    check(!r3d_may_report_direct3d(&device), "3D reported after a refusal");
}

static void start_up(void)
{
    struct r3d_setup s = fresh();
    uint32_t i, untouched = 1;
    check(r3d_start(&device, &io, &s) == R3D_OK, "healthy start-up");
    check(device.stage == R3D_COMMANDS_RUN && !bad_packets, "commands run");
    check(!r3d_may_report_direct3d(&device), "3D reported before drawing works");
    check(power_ran_first, "power controller runs first, with its tables ready");
    check(defaults_done && context_writes == 165, "drawing defaults reach the engine");
    check(!past_window, "register access past the window");
    check(reg[0x28C5C / 4] == 16 && reg[0x98F8 / 4] == 0x02010002, "chip setup values");
    check(reg[0x9058 / 4] == 0x80010081u, "bits that must stay were changed");
    check((reg[0x3E18 / 4] & 1) == 0 && !reg[0x6B40 / 4], "interrupts stay off");
    for (i = 0; i < sizeof(vram) / 4; ++i)
        if ((i < RING_OFFSET / 4 || i >= (RING_OFFSET + R3D_RESERVE) / 4) &&
            vram[i] != 0xA5A5A5A5u) untouched = 0;
    check(untouched, "memory outside the reserve was written");
    r3d_stop(&device);
    check((reg[R3D_CP_ME_CNTL / 4] & R3D_CP_HALT) == R3D_CP_HALT &&
          device.stage == R3D_OFF, "stop halts the engine");
}

/* The same start with every register inside the window, and with the least. */
static void windows(void)
{
    static uint32_t first[0x10000];
    static const uint32_t sizes[] = {0x40000, 0x20000, 0x10000};
    unsigned i;
    for (i = 0; i < 3; ++i) {
        struct r3d_setup s = fresh();
        window = io.window = sizes[i];
        check(r3d_start(&device, &io, &s) == R3D_OK && !past_window, "register window size");
        if (!i) memcpy(first, reg, sizeof(reg));
        check(!memcmp(first, reg, sizeof(reg)), "registers differ by window size");
    }
    {
        struct r3d_setup s = fresh();
        window = io.window = 0x8000;
        refused(&s, R3D_FAULT_BAD_CALL, "register window too small");
    }
}

/* Queue enough commands to go around the ring more than twice. */
static void keep_running(void)
{
    struct r3d_setup s = fresh();
    uint32_t i;
    int right = 1;
    r3d_start(&device, &io, &s);
    for (i = 0; i < 3000 && right; ++i) {
        right = r3d_ring_begin(&device.ring, 3, engine_read);
        r3d_ring_config_reg(&device.ring, R3D_SCRATCH_REG0 + 4, i ^ 0x5555);
        right = right && r3d_submit(&device) && reg[R3D_SCRATCH_REG0 / 4 + 1] == (i ^ 0x5555);
    }
    check(right && !bad_packets, "long command stream");
}

static void refusals(void)
{
    struct r3d_setup s;
    unsigned permit;
    for (permit = 1; permit < 8; permit <<= 1) {
        s = fresh();
        s.permits &= ~permit;
        refused(&s, R3D_FAULT_NOT_PERMITTED, "missing permit");
    }
    s = fresh(); s.id.device = 0x9640; refused(&s, R3D_FAULT_WRONG_CHIP, "other Sumo chip");
    s = fresh(); s.id.device = 0x1111; refused(&s, R3D_FAULT_WRONG_CHIP, "other card");
    s = fresh(); s.pfp.size -= 4; refused(&s, R3D_FAULT_FIRMWARE, "short firmware");
    s = fresh(); s.rlc.size = 0; refused(&s, R3D_FAULT_FIRMWARE, "no power controller firmware");
    s = fresh(); s.me.data = 0; refused(&s, R3D_FAULT_FIRMWARE, "no firmware");
    s = fresh(); me[100] ^= 1; refused(&s, R3D_FAULT_FIRMWARE, "changed firmware"); me[100] ^= 1;
    s = fresh(); kind = DEAD; refused(&s, R3D_FAULT_NO_ANSWER, "chip does not answer");
    s = fresh(); reg[R3D_CONFIG_MEMSIZE / 4] = 0xFFFFFFFFu;
    reg[R3D_MC_VM_FB_LOCATION / 4] = 0x01FF0000u;
    refused(&s, R3D_FAULT_NO_ANSWER, "memory size does not answer");
    s = fresh(); reg[R3D_CONFIG_MEMSIZE / 4] = 0;
    refused(&s, R3D_FAULT_MEMORY_LAYOUT, "no video memory");
    s = fresh(); reg[R3D_MC_VM_FB_LOCATION / 4] = ((FB_BASE - 1) << 16) | FB_BASE;
    refused(&s, R3D_FAULT_MEMORY_LAYOUT, "memory ends before it starts");
    s = fresh(); reg[R3D_CONFIG_MEMSIZE / 4] = (16u << 20) + 1;
    refused(&s, R3D_FAULT_MEMORY_LAYOUT, "memory larger than its window");
    s = fresh(); s.reserve_offset += 256; refused(&s, R3D_FAULT_RING_PLACE, "unaligned ring");
    s = fresh(); s.reserve_offset = VRAM_BYTES - R3D_RESERVE + 4096;
    refused(&s, R3D_FAULT_RING_PLACE, "ring past the end");
    s = fresh(); s.picture_bytes = RING_OFFSET + 1;
    refused(&s, R3D_FAULT_RING_PLACE, "ring on the picture");
    s = fresh(); reg[R3D_MC_VM_FB_LOCATION / 4] = 0x010000FFu;
    reg[R3D_CONFIG_MEMSIZE / 4] = 32u << 20;
    s.reserve_offset = (16u << 20) - 4096;
    refused(&s, R3D_FAULT_RING_PLACE, "reserve across a 4 GB line");
    s = fresh(); s.reserve = 0; refused(&s, R3D_FAULT_BAD_CALL, "no ring memory");
}

static void late_failure(enum fault_kind bad, enum r3d_fault wanted, const char *what)
{
    struct r3d_setup s = fresh();
    kind = bad;
    check(r3d_start(&device, &io, &s) == wanted, what);
    check((reg[R3D_CP_ME_CNTL / 4] & R3D_CP_HALT) == R3D_CP_HALT &&
          device.stage == R3D_OFF, "engine left running after a failure");
}

static void ring_rules(void)
{
    static uint32_t words[64];
    struct r3d_ring r;
    check(!r3d_ring_init(&r, words, 48), "ring length not a power of two");
    check(!r3d_ring_init(&r, words, 16), "ring too short");
    r3d_ring_init(&r, words, 64);
    check(r3d_ring_begin(&r, 40, 0), "room for 40 words");
    for (; r.reserved > 16;) r3d_ring_word(&r, 1);
    check(r3d_ring_end(&r) && r.write == 32, "whole fetches only");
    check(!r3d_ring_begin(&r, 17, 0) && !r.broken, "full ring waits");
    check(r3d_ring_begin(&r, 16, 0) && r3d_ring_end(&r), "last free fetch");
    r3d_ring_init(&r, words, 64);
    r3d_ring_begin(&r, 16, 0);
    { int i; for (i = 0; i < 17; ++i) r3d_ring_word(&r, 1); }
    check(!r3d_ring_end(&r) && !r3d_ring_begin(&r, 1, 0), "overfilling is final");
    r3d_ring_init(&r, words, 64);
    r3d_ring_begin(&r, 3, 0);
    r3d_ring_config_reg(&r, 0x5428, 0);
    check(!r3d_ring_end(&r), "register outside the config range");
    r3d_ring_init(&r, words, 64);
    check(!r3d_ring_begin(&r, 3, 64) && r.broken, "impossible read position");
}

/* Only the picture that was drawn may differ from the plan. */
static void drawing(void)
{
    struct r3d_setup s = fresh();
    const uint32_t *source = vram + (RING_OFFSET + R3D_AT_SOURCE) / 4;
    const uint32_t *target = vram + (RING_OFFSET + R3D_AT_TARGET) / 4;
    uint32_t i, j, same = 1, outside = 1;
    check(r3d_draw_test(&device) == R3D_FAULT_BAD_CALL, "drawing before start-up");
    check(r3d_start(&device, &io, &s) == R3D_OK, "start before drawing");
    check(r3d_draw_test(&device) == R3D_OK && !bad_packets, "rectangle drawn");
    if (*refusal) printf("simulated engine refused: %s\n", refusal);
    check(drawings == 1 && device.stage == R3D_RECTANGLE_TESTED, "drawn once");
    for (i = 0; i < 4096; ++i) if (source[i] != r3d_test_pixel(i) || target[i] != source[i]) same = 0;
    check(same, "all 4,096 pixels arrived");
    for (i = 0; i < sizeof(vram) / 4; ++i)
        if ((i < RING_OFFSET / 4 || i >= (RING_OFFSET + R3D_RESERVE) / 4) &&
            vram[i] != 0xA5A5A5A5u) outside = 0;
    check(outside, "drawing wrote outside the reserve");
    for (i = 0, same = 0; i < 4096; ++i) {
        if (r3d_test_pixel(i) == target[4096]) ++same; /* the blank color */
        for (j = 0; j < 4; ++j) state.context[(r3d_test_pixel(i) >> (8 * j)) & 255] = 0xABCD;
    }
    for (i = 0; i < 256; ++i) if (state.context[i] != 0xABCD) ++same;
    check(!same, "test picture uses every byte value and never the blank color");
    check(!r3d_may_report_direct3d(&device), "3D reported after only a rectangle");
    check(r3d_draw_test(&device) == R3D_FAULT_BAD_CALL &&
          device.stage == R3D_RECTANGLE_TESTED, "drawing test runs once");
    r3d_stop(&device);
    check(r3d_draw_test(&device) == R3D_FAULT_BAD_CALL, "drawing after stop");
}

/* Commands that go around the end of the ring must still draw. */
static void drawing_late(void)
{
    struct r3d_setup s = fresh();
    int i;
    r3d_start(&device, &io, &s);
    for (i = 0; i < 1024 && device.ring.write != R3D_RING_WORDS - 48; ++i) {
        r3d_ring_begin(&device.ring, 1, engine_read);
        r3d_ring_word(&device.ring, R3D_PACKET_PAD);
        r3d_submit(&device);
    }
    check(r3d_draw_test(&device) == R3D_OK && device.ring.write < 1024, "drawing across the ring end");
}

static void drawing_fails(enum draw_trouble bad, enum r3d_fault wanted, const char *what)
{
    struct r3d_setup s = fresh();
    check(r3d_start(&device, &io, &s) == R3D_OK, "start before a bad drawing");
    trouble = bad;
    if (wanted == R3D_FAULT_PAGE_TABLES) reg[R3D_VM_CONTEXT0_CNTL / 4] = 1;
    check(r3d_draw_test(&device) == wanted && device.fault == wanted, what);
    check(wanted != R3D_FAULT_PAGE_TABLES || !drawings, "drew through page tables");
    check((reg[R3D_CP_ME_CNTL / 4] & R3D_CP_HALT) == R3D_CP_HALT && device.stage == R3D_OFF &&
          !r3d_may_report_direct3d(&device), "engine left running after a bad drawing");
}

int main(void)
{
    make_file(pfp, sizeof(pfp), 0xC9A5B236u);
    make_file(me, sizeof(me), 0xF28315C3u);
    make_file(rlc, sizeof(rlc), 0x2BC9BA35u);
    start_up();
    windows();
    keep_running();
    refusals();
    late_failure(HUNG, R3D_FAULT_TIMEOUT, "engine hangs");
    late_failure(BAD_SCRATCH, R3D_FAULT_SCRATCH, "test register broken");
    late_failure(WRONG_SPOT, R3D_FAULT_TIMEOUT, "command changes the wrong register");
    drawing();
    drawing_late();
    drawing_fails(DRAWS_NOTHING, R3D_FAULT_PIXELS, "nothing drawn");
    drawing_fails(NEVER_DONE, R3D_FAULT_TIMEOUT, "drawing never ends");
    drawing_fails(ONE_BIT_WRONG, R3D_FAULT_PIXELS, "one wrong bit");
    drawing_fails(SPOILS_SOURCE, R3D_FAULT_STRAY_PIXELS, "source picture changed");
    drawing_fails(STRAY_BEFORE, R3D_FAULT_STRAY_PIXELS, "pixel before the target");
    drawing_fails(STRAY_AFTER, R3D_FAULT_STRAY_PIXELS, "pixel after the target");
    drawing_fails(NO_TROUBLE, R3D_FAULT_PAGE_TABLES, "page tables in use");
    ring_rules();
    printf("%s: %d checks, %d failed (simulated engine)\n",
           failures ? "FAIL" : "PASS", checks, failures);
    return failures != 0;
}
