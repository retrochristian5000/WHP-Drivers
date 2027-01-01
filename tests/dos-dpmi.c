#include "dpmi.h"
#include <i86.h>
#include <assert.h>
#include <string.h>

static const struct {
    struct whp_dpmi_reply r;
    const char *wanted, *excluded;
} cases[] = {
    {{0x1687,0xffff,0xffff,0xffff,0xffff,0,0},
     "host not detected", "host advertised"},
    {{1,0,0,0,0,0,0}, "host not detected", "host advertised"},
    {{0,0,2,0x005a,0,0x9000,0x0200}, "DPMI 0.90 host advertised, 16-bit", "16/32-bit"},
    {{0,1,3,0x0100,0x100,0x9000,0x0200}, "DPMI 1.00 host advertised, 16/32-bit", "inconsistent"},
    {{0,1,4,0x005a,0x10,0x9000,0x0200}, "private area: 256 bytes", "inconsistent"},
    {{0,1,6,0x005a,0,0xffff,0x10}, "FFFF:0010 (not invoked)", "inconsistent"},
    {{0,1,3,0x0090,0,0x9000,0x0200}, "response inconsistent", "host advertised"},
    {{0,1,2,0x005a,0,0x9000,0x0200}, "response inconsistent", "host advertised"},
    {{0,1,0,0x005a,0,0x9000,0x0200}, "response inconsistent", "host advertised"},
    {{0,1,0xff,0x005a,0,0x9000,0x0200}, "response inconsistent", "host advertised"},
    {{0,0xffff,3,0x005a,0,0x9000,0x0200}, "response inconsistent", "host advertised"},
    {{0,2,3,0x005a,0,0x9000,0x0200}, "Uninterpreted host flags: 0002h", "16/32-bit"},
    {{0,1,3,0,0,0x9000,0x0200}, "response inconsistent", "host advertised"},
    {{0,1,3,0x005a,0xffff,0x9000,0x0200}, "response inconsistent", "host advertised"},
    {{0,1,3,0x005a,0,0,0}, "response inconsistent", "host advertised"},
    {{0,1,3,0x005a,0,0xa000,0}, "response inconsistent", "host advertised"},
    {{0,1,3,0x005a,0,0,0x500}, "0000:0500 (not invoked)", "inconsistent"}
};
static size_t sample;
static unsigned int calls;
void segread(struct SREGS *s) { s->ds = 0x1234; s->es = 0x5678; }
int int86x(int vector, union REGS *in, union REGS *out, struct SREGS *s)
{
    const struct whp_dpmi_reply *r = &cases[sample].r;
    assert(vector == 0x2f && ++calls == 1u && in->w.ax == 0x1687);
    assert(in->w.bx == 0xffff && in->w.cx == 0xffff &&
           in->w.dx == 0xffff && in->w.si == 0xffff);
    assert(s->ds == 0x1234 && s->es == 0 && in->w.di == 0);
    out->w.ax = r->ax; out->w.bx = r->bx; out->w.cx = r->cx;
    out->w.dx = r->dx; out->w.si = r->si; out->w.di = r->di; s->es = r->es;
    return 0;
}
int main(void)
{
    for (sample = 0; sample < sizeof(cases)/sizeof(cases[0]); ++sample) {
        FILE *f = tmpfile();
        char buf[512]; size_t n;
        assert(f);
        calls = 0;
        whp_dpmi_report(f);
        assert(calls == 1u);
        rewind(f);
        n = fread(buf, 1, sizeof(buf)-1, f); buf[n] = 0;
        assert(strstr(buf, cases[sample].wanted) && !strstr(buf, cases[sample].excluded));
        fclose(f);
    }
    printf("DOS DPMI: %zu installation-response cases passed\n", sample);
    return 0;
}
