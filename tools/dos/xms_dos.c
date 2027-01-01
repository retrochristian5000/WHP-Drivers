/* Real-mode OpenWatcom only. The manager is a far procedure, not an INT. */
#include <i86.h>
#include <stddef.h>
#include <string.h>
#include "xms.h"

typedef char check_xms_layout[
    sizeof(void *) == 2 && offsetof(struct whp_xms, segment) == 2 &&
    offsetof(struct whp_xms, ax) == 4 && offsetof(struct whp_xms, dx) == 8 &&
    offsetof(struct whp_xms, cx) == 12 && offsetof(struct whp_xms, bx) == 16
    ? 1 : -1];

int whp_xms_find(struct whp_xms *r)
{
    union REGS in, out;
    struct SREGS seg;
    memset(&in, 0, sizeof(in));
    in.w.ax = 0x4300u;
    int86(0x2f, &in, &out);
    if (out.h.al != 0x80u)
        return 0;
    segread(&seg);
    seg.es = 0;
    in.w.ax = 0x4310u;
    int86x(0x2f, &in, &out, &seg);
    r->segment = seg.es;
    r->offset = out.w.bx;
    return 1;
}

/* NT is fixed on 8086/286 in real mode. Check whether FLAGS bit 14 can
 * change and immediately restore the saved flags. A masked bit in a VDM
 * simply selects the 16-bit query. No 386 instructions in this test. */
static unsigned int has_wide_regs(void);
#pragma aux has_wide_regs = \
    "pushf" "pop dx" "mov ax,dx" "xor ax,4000h" \
    "push ax" "popf" "pushf" "pop ax" "push dx" "popf" \
    "xor ax,dx" "and ax,4000h" \
    value [ax] modify exact [ax dx]

/* Save the destination and segments around the far call. Set BL to zero
 * because some managers leave it untouched on successful 08h calls.
 * SI addresses the entry pointer at the beginning of the register block.
 * 66h widens only the indicated instructions in the guarded 88h path. */
static void call16(struct whp_xms *r, unsigned int request);
#pragma aux call16 = \
    "push bp" "push ds" "push es" "push si" \
    "xor bx,bx" "xor dx,dx" "call dword ptr [si]" \
    "pop si" "pop es" "pop ds" "pop bp" "cld" \
    "mov [si+4],ax" "mov [si+8],dx" "mov [si+16],bx" \
    parm [si] [ax] modify exact [ax bx cx dx di]

static void call88(struct whp_xms *r);
#pragma aux call88 = \
    "push bp" "push ds" "push es" "push si" \
    0x66 "xor ax,ax" 0x66 "xor cx,cx" 0x66 "xor dx,dx" \
    "xor bx,bx" "mov ah,88h" "call dword ptr [si]" \
    "pop si" "pop es" "pop ds" "pop bp" "cld" \
    0x66 "mov [si+4],ax" 0x66 "mov [si+8],dx" \
    0x66 "mov [si+12],cx" "mov [si+16],bx" \
    parm [si] modify exact [ax bx cx dx di]

void whp_xms_call(struct whp_xms *r, unsigned int request)
{
    r->ax = r->dx = r->cx = 0;
    r->bx = 0x80u;
    if (request == 0x8800u) {
        if (has_wide_regs())
            call88(r);
    } else if (request == 0 || request == 0x0700u || request == 0x0800u) {
        call16(r, request);
    }
}
