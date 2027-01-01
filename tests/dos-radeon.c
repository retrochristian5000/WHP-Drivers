/* Exercise the DOS entry point, PCI/ATOM checks, banked driver and cleanup
 * with a synthetic BIOS. Like the target, this test uses little-endian words. */
#include <assert.h>
#include "atom-ports-fixture.h"
#define main r6410_main
#include "../tools/dos/r6410.c"
#undef main

static uint8_t rom[FIXTURE_BYTES], screen[4000], rows = 24;
static uint16_t modes[] = { 0x4111, 0x125, 0xffff };
static uint16_t frame[10 * 32768];
static unsigned active, bank, switches, restores, keys, fail, text_cursor;
static unsigned pitch = 1344, step = 4, size_kb = 64;

static void *test_pointer(unsigned segment, unsigned offset)
{
    unsigned long address = 16UL * segment + offset;
    if (address == 0x484) return &rows;
    if (address == 0xb8000) return screen;
    if (address >= 0xc0000 && address < 0xc0000 + sizeof(rom))
        return rom + (address - 0xc0000);
    if (address >= 0x80000 && address < 0x80000 + sizeof(modes))
        return (uint8_t *)modes + (address - 0x80000);
    assert(segment == 0xa000 && active && switches && offset < size_kb * 1024);
    assert(bank * step * 1024UL + offset < sizeof(frame));
    return (uint8_t *)frame + bank * step * 1024UL + offset;
}

static void int86x(unsigned vector, union REGS *in, union REGS *out,
                   struct SREGS *seg)
{
    uint8_t *p = (uint8_t *)in->w.di;
    assert(vector == 0x10 && !seg->es && !active);
    out->w.ax = 0x4f;
    if (in->w.ax == 0x4f00) {
        assert(!memcmp(p, "VBE2", 4));
        memcpy(p, "VESA", 4);
        put16(p, 4, 0x300);
        put16(p, 16, 0x8000);
        put16(p, 18, 10);
        return;
    }
    assert(in->w.ax == 0x4f01 && in->w.cx == 0x125);
    put16(p, 0, fail == 1 ? 0xdb : 0x9b);
    p[2] = 5;
    put16(p, 4, step);
    put16(p, 6, size_kb);
    put16(p, 8, 0xa000);
    put16(p, 16, pitch);
    put16(p, 18, 640);
    put16(p, 20, 480);
    p[24] = 1; p[25] = 16; p[27] = 6;
    p[31] = 5; p[32] = 11; p[33] = 6; p[34] = 5; p[35] = 5;
    put16(p, 50, 4096); /* must ignore linear pitch */
}

static void int86(unsigned vector, union REGS *in, union REGS *out)
{
    memset(out, 0, sizeof(*out));
    if (vector == 0x1a) {
        if (in->w.ax == 0xb101) {
            out->w.dx = 0x4350; out->w.bx = 0x0210;
        } else if (in->w.ax == 0xb102) {
            assert(in->w.cx == 0x9644 && in->w.dx == 0x1002 && !in->w.si);
            out->w.bx = 8;
        } else {
            assert(in->w.ax == 0xb109 && in->w.bx == 8);
            assert(in->w.di == 10 || in->w.di == 4);
            out->w.cx = in->w.di == 10 ? 0x300 : (fail == 2 ? 1 : 3);
        }
        return;
    }
    if (vector == 0x16) {
        assert(active && !in->w.ax);
        ++keys;
        return;
    }
    assert(vector == 0x10);
    switch (in->w.ax) {
    case 0x0f00: out->w.ax = 0x5003; break;
    case 0x0300: out->w.dx = 0x1240; break;
    case 0x0200: text_cursor = in->w.dx; break;
    case 0x4f02:
        assert(in->w.bx == 0x125);
        memset(screen, 0, sizeof(screen));
        active = 1;
        out->w.ax = fail == 3 ? 0x14f : 0x4f;
        break;
    case 0x4f03:
        out->w.ax = 0x4f;
        out->w.bx = fail == 4 ? 0x4125 : 0x125;
        break;
    case 0x4f05:
        assert(active && !in->w.bx && in->w.dx == switches * size_kb / step);
        bank = in->w.dx;
        ++switches;
        out->w.ax = fail == 5 && switches == 2 ? 0x14f : 0x4f;
        break;
    case 3: active = 0; ++restores; break;
    default: assert(0);
    }
}

static void run_test(unsigned fault)
{
    char *args[] = { "R6410", "/TEST", NULL };
    unsigned x, y;
    fail = fault;
    switches = restores = keys = text_cursor = 0;
    memset(screen, 0x5a, sizeof(screen));
    memset(frame, 0xa5, sizeof(frame));
    assert(r6410_main(2, args) == (fault ? 1 : 0));
    assert(!active && restores == (unsigned)(!fault || fault >= 3));
    assert(keys == (unsigned)!fault);
    if (restores) assert(text_cursor == 0x1240);
    for (x = 0; x < sizeof(screen); ++x) assert(screen[x] == 0x5a);
    if (fault) {
        assert(switches == (fault == 5 ? 2u : 0u));
        assert(frame[32768] == 0xa5a5);
        return;
    }
    for (y = 0; y < 480; ++y) {
        for (x = 0; x < pitch / 2; ++x) {
            unsigned bar = x / 80;
            unsigned expected = (bar & 1 ? 0 : 31) | (bar & 2 ? 0 : 0xf800) |
                                (bar & 4 ? 0 : 0x7e0);
            assert(frame[y * pitch / 2 + x] == (x < 640 ? expected : 0xa5a5));
        }
    }
}

int main(void)
{
    char *args[] = { "R6410", NULL };
    struct whp_dos_video v;
    unsigned i;
    (void)build_random;
    build_board(rom);
    assert(!r6410_main(1, args));
    assert(!switches && !restores && !keys);
    assert(!whp_dos_video_mode(&v, 0x125, mode_info, 256, 9));
    assert(!whp_dos_video_mode(&v, 0x125, mode_info, 255, 10));
    mode_info[33] = 5;
    assert(!whp_dos_video_mode(&v, 0x125, mode_info, 256, 10));
    for (i = 0; i <= 5; ++i) run_test(i);
    step = size_kb = 1; /* multiple switches per line */
    pitch = 1280;
    run_test(0);
    assert(switches == 600);
    puts("DOS Radeon display: simulated BIOS and banked pixels passed");
    return 0;
}
