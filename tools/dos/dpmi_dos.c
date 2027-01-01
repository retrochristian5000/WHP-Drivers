#include <i86.h>
#include <string.h>
#include "dpmi.h"

void whp_dpmi_query(struct whp_dpmi_reply *reply)
{
    union REGS in, out;
    struct SREGS seg;
    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    segread(&seg);
    seg.es = 0;
    in.w.ax = 0x1687u;
    /* Nonzero sentinels reveal missing outputs. ES:DI is never called. */
    in.w.bx = in.w.cx = in.w.dx = in.w.si = 0xffffu;
    int86x(0x2f, &in, &out, &seg);
    reply->ax = out.w.ax;
    reply->bx = out.w.bx;
    reply->cx = out.w.cx;
    reply->dx = out.w.dx;
    reply->si = out.w.si;
    reply->es = seg.es;
    reply->di = out.w.di;
}
