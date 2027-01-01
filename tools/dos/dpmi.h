#ifndef WHP_DOS_DPMI_H
#define WHP_DOS_DPMI_H
#include <stdint.h>
#include <stdio.h>
/* INT 2Fh AX=1687h, real-mode/V86 installation query. No INT 31h call. */
struct whp_dpmi_reply {
    uint16_t ax, bx, cx, dx, si, es, di;
};
void whp_dpmi_query(struct whp_dpmi_reply *reply);
void whp_dpmi_report(FILE *out);
#endif
