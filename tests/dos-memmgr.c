/* Synthetic DOS device and shared old-VCPI/QEMM query fixtures. */
#include "memmgr.h"
#include <i86.h>
#include <assert.h>
#include <string.h>

enum fixture { ABSENT, DEVICE, FILE_NAME, IOCTL_FAIL, CLOSE_FAIL };
static enum fixture qemm, max, current;
static const char *name;
static unsigned int opens, closes, ioctls, qpi_calls;
static unsigned int open_handle, qpi_ah, qpi_segment, qpi_offset;

uint16_t memmgr_pointer(const void *p)
{
    name = p;
    return 0x5678;
}
void segread(struct SREGS *seg) { seg->ds = 0x1111; seg->es = 0x2222; }

int int86x(int vector, union REGS *in, union REGS *out, struct SREGS *seg)
{
    memset(out, 0, sizeof(*out));
    if (vector == 0x21) {
        assert(in->w.ax == 0x3d00 && in->w.dx == 0x5678 &&
               seg->ds == 0x1234 && !open_handle);
        assert(!strcmp(name, "QEMM386$") || !strcmp(name, "386MAX$$"));
        current = !strcmp(name, "QEMM386$") ? qemm : max;
        ++opens;
        if (current == ABSENT) {
            out->w.cflag = 1;
            out->w.ax = 2;
        } else {
            open_handle = 5;
            out->w.ax = 5;
        }
    } else {
        assert(vector == 0x67 && in->w.ax == 0x3f00 &&
               in->w.cx == 0x5145 && in->w.dx == 0x4d4d &&
               in->w.di == 0 && seg->es == 0 && !open_handle);
        ++qpi_calls;
        out->w.ax = qpi_ah << 8;
        out->w.di = qpi_offset;
        seg->es = qpi_segment;
        /* EMS-style AH status is independent of caller flags. */
        out->w.cflag = 1;
    }
    return 0;
}

int int86(int vector, union REGS *in, union REGS *out)
{
    assert(vector == 0x21 && open_handle == 5 && in->w.bx == 5);
    memset(out, 0, sizeof(*out));
    if (in->w.ax == 0x4400) {
        ++ioctls;
        out->w.dx = current == FILE_NAME ? 0 : 0x80;
        out->w.cflag = current == IOCTL_FAIL;
    } else {
        assert(in->w.ax == 0x3e00);
        ++closes;
        open_handle = 0;
        out->w.cflag = current == CLOSE_FAIL;
    }
    return 0;
}

static void check(enum fixture q, enum fixture m, unsigned int ready,
                  unsigned int ah, unsigned int seg, unsigned int off,
                  const char *one, const char *two)
{
    char result[512];
    size_t n;
    FILE *f = tmpfile();
    assert(f);
    qemm = q;
    max = m;
    qpi_ah = ah;
    qpi_segment = seg;
    qpi_offset = off;
    opens = closes = ioctls = qpi_calls = open_handle = 0;
    whp_memmgr_report(f, ready);
    rewind(f);
    n = fread(result, 1, sizeof(result)-1, f);
    assert(feof(f) && !ferror(f));
    result[n] = 0;
    fclose(f);
    assert(strstr(result, one) && strstr(result, two));
    assert(opens == 2 && closes == (unsigned int)((q != ABSENT) + (m != ABSENT)) &&
           ioctls == closes && !open_handle && qpi_calls == !!ready);
}

int main(void)
{
    check(ABSENT, ABSENT, 0, 0, 0x7000, 0x100, "skipped", "Identity: unknown");
    check(ABSENT, DEVICE, 1, 0, 0x7000, 0x100,
          "7000:0100 (not called)", "386MAX-named device; QPI is not identity");
    check(DEVICE, ABSENT, 1, 0, 0x7000, 0x100,
          "7000:0100 (not called)", "QEMM-named device, not full QPI");
    check(ABSENT, ABSENT, 1, 0, 0x7000, 0x100,
          "7000:0100 (not called)", "Identity: unknown");
    check(DEVICE, DEVICE, 1, 0, 0x7000, 0x100,
          "7000:0100 (not called)", "Identity: ambiguous");
    check(FILE_NAME, DEVICE, 1, 0, 0x7000, 0x100,
          "file (not device)", "386MAX-named device");
    check(FILE_NAME, FILE_NAME, 1, 0, 0x7000, 0x100,
          "file (not device)", "Identity: unknown");
    check(DEVICE, ABSENT, 1, 0x84, 0x7000, 0x100,
          "not confirmed (AH=84h)", "QEMM-named device");
    check(DEVICE, ABSENT, 0, 0, 0x7000, 0x100,
          "skipped", "QEMM-named device");
    check(IOCTL_FAIL, CLOSE_FAIL, 1, 0, 0x7000, 0x100,
          "device query failed", "close failed");
    check(DEVICE, ABSENT, 1, 0, 0, 0, "invalid pointer", "QEMM-named device");
    check(ABSENT, ABSENT, 1, 0, 0xb800, 0, "invalid pointer", "Identity: unknown");
    check(ABSENT, ABSENT, 1, 0, 0xffff, 0xffff, "invalid pointer", "Identity: unknown");
    check(ABSENT, ABSENT, 1, 0, 0x40, 0, "invalid pointer", "Identity: unknown");
    check(ABSENT, ABSENT, 1, 0, 0xf000, 0x100, "F000:0100", "Identity: unknown");
    puts("DOS manager identity: 15 QEMM/MAX, false-file, failure and pointer cases passed");
    return 0;
}
