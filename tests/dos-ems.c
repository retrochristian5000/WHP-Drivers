/* No DOS, XMS or EMS manager needed. Check the complete query sequence. */
#include "ems.h"
#include <i86.h>
#include <assert.h>
#include <string.h>

static uint16_t segment, offset, status, version = 0x40;
static uint16_t frame = 0xe000, frame_status, pages_status, available, total;
static const char *name = "EMMXXXX0";
static unsigned int vectors, reads, calls;

void segread(struct SREGS *seg) { seg->es = 0x1111; }

void int86x(int vector, union REGS *in, union REGS *out, struct SREGS *seg)
{
    assert(vector == 0x21 && in->w.ax == 0x3567 && !seg->es);
    assert(!vectors && !reads && !calls);
    ++vectors;
    seg->es = segment;
    out->w.bx = offset;
}

const unsigned char *ems_header(unsigned int s, unsigned int o)
{
    assert(vectors == 1 && !calls && s == segment && o == 10);
    ++reads;
    return (const unsigned char *)name;
}

void int86(int vector, union REGS *in, union REGS *out)
{
    static const unsigned int allowed[] = {0x4000, 0x4600, 0x4200, 0x4100};
    assert(vector == 0x67 && reads == 1 && calls < 4);
    assert(in->w.ax == allowed[calls]);
    memset(out, 0, sizeof(*out));
    switch (calls++) {
    case 0: out->w.ax = status; break;
    case 1: out->w.ax = version; break;
    case 2: out->w.ax = pages_status; out->w.bx = available; out->w.dx = total; break;
    case 3: out->w.ax = frame_status; out->w.bx = frame; break;
    }
}

static void check(unsigned int expected_reads, unsigned int expected_calls,
                  const char *first, const char *second)
{
    char text[256];
    FILE *f = tmpfile();
    size_t length;
    assert(f);
    vectors = reads = calls = 0;
    assert(whp_ems_report(f) == (expected_calls == 4));
    rewind(f);
    length = fread(text, 1, sizeof(text) - 1, f);
    assert(feof(f) && !ferror(f));
    text[length] = 0;
    fclose(f);
    assert(vectors == 1 && reads == expected_reads && calls == expected_calls);
    assert(strstr(text, first) && strstr(text, second));
    if (calls < 4 || pages_status || available > total)
        assert(!strstr(text, "KiB"));
}

int main(void)
{
    check(0, 0, "no handler", "capacity unknown");
    segment = 0x40;
    check(0, 0, "unsafe vector", "capacity unknown");
    segment = 0x9fff;
    check(0, 0, "unsafe vector", "capacity unknown");
    segment = 0xb800;
    check(0, 0, "unsafe vector", "capacity unknown");
    segment = 0xffff;
    check(0, 0, "unsafe vector", "capacity unknown");
    segment = 0xf100; offset = 0xffff;
    check(0, 0, "unsafe vector", "capacity unknown");
    segment = 0xd000; offset = 0x1122;
    name = "EMMXXXXO";
    check(1, 0, "no EMMXXXX0", "capacity unknown");
    name = "EMMXXXX0"; status = 0x8100;
    check(1, 1, "status failed", "AH=81h");
    status = 0; version = 0x8400;
    check(1, 2, "version failed", "AH=84h");
    version = 0x3a;
    check(1, 2, "unrecognized version", "3Ah");
    version = 0x32; total = 256;
    check(1, 4, "LIM 3.2", "0/4096 KiB");
    version = 0x40; available = 4096; total = 65535;
    check(1, 4, "segment E000h", "65536/1048560 KiB");
    frame_status = 0x8000;
    check(1, 4, "frame unknown", "4096/65535 pages");
    frame_status = 0; frame = 0xffff; total = 12;
    check(1, 4, "no usable page frame", "inconsistent");
    frame = 0xd000; pages_status = 0x8100;
    check(1, 4, "segment D000h", "counts unknown (AH=81h)");
    puts("DOS EMS: absent, unsafe, unrecognized and active manager cases passed");
    return 0;
}
