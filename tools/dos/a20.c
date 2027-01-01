/* INT 15h A20 diagnostics. The BIOS or a memory manager supplies the
 * answers. Do not toggle the gate, test aliases or touch controller ports. */
#include "a20.h"
#include <i86.h>
#include <string.h>

static void query(union REGPACK *regs, unsigned int ax)
{
    struct SREGS segments;

    segread(&segments);
    memset(regs, 0, sizeof(*regs));
    regs->w.ds = segments.ds;
    regs->w.es = segments.es;
    regs->w.ax = ax;
    /* An unhandled call must not look like a successful empty reply.
     * intrf preserves input carry. BX bits 2..14 are reserved on 2403h. */
    regs->w.flags = INTR_CF;
    regs->w.bx = 0xffffu;
    intrf(0x15, regs);
}

static int failed(FILE *stream, const union REGPACK *regs)
{
    unsigned int ah = regs->w.ax >> 8;
    int carry = (regs->w.flags & INTR_CF) != 0;

    if (!carry && !ah)
        return 0;
    if (carry && ah == 0x86u)
        fputs("unknown (unsupported)\n", stream);
    else if (carry && ah == 1u)
        fputs("unknown (keyboard controller secure)\n", stream);
    else
        fprintf(stream, "unknown (CF=%d AH=%02Xh)\n", carry, ah);
    return 1;
}

void whp_a20_report(FILE *stream)
{
    union REGPACK state, support;
    unsigned int bx;

    query(&state, 0x2402u);
    query(&support, 0x2403u);

    fputs("  BIOS A20 state (2402h): ", stream);
    if (!failed(stream, &state)) {
        /* Some AMI firmware reports a controller timeout in CX. */
        if (state.w.cx == 0xffffu)
            fputs("unknown (CX=FFFFh, possible timeout)\n", stream);
        else if (state.w.ax > 1u)
            fprintf(stream, "unknown (AL=%02Xh)\n", (unsigned int)state.w.ax);
        else
            fputs(state.w.ax ? "enabled\n" : "disabled\n", stream);
    }

    fputs("  BIOS A20 methods (2403h): ", stream);
    if (failed(stream, &support))
        return;
    bx = support.w.bx;
    if (bx & 0x7ffcu) {
        fprintf(stream, "unknown (BX=%04Xh, reserved bits)\n", bx);
        return;
    }
    fprintf(stream, "BX=%04Xh ", bx);
    if (!(bx & 3u))
        fputs("none listed", stream);
    if (bx & 1u)
        fputs("8042", stream);
    if (bx & 2u)
        fputs((bx & 1u) ? " + port 92h" : "port 92h", stream);
    if (bx & 0x8000u)
        fputs(" (extra data flagged)", stream);
    fputc('\n', stream);
}
