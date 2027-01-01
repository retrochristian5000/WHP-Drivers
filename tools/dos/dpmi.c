/* DPMI 0.9/1.0 1687h: host-advertised capabilities, not an active client. */
#include "dpmi.h"

void whp_dpmi_report(FILE *out)
{
    struct whp_dpmi_reply r;
    uint32_t entry;
    unsigned int cpu, major, minor;
    whp_dpmi_query(&r);
    if (r.ax != 0u) {
        fprintf(out, "  DPMI host not detected (AX=%04Xh).\n", (unsigned int)r.ax);
        return;
    }
    cpu = r.cx & 0xffu;
    major = r.dx >> 8;
    minor = r.dx & 0xffu;
    entry = ((uint32_t)r.es << 4) + r.di;
    if (entry < 0x500UL || (entry >= 0xa0000UL && entry < 0xc0000UL) ||
        r.bx == 0xffffu || cpu < 2u || cpu == 0xffu ||
        (!major && !minor) || major == 0xffu || minor > 99u ||
        r.si == 0xffffu || ((r.bx & 1u) && cpu == 2u)) {
        fprintf(out, "  DPMI AX=0 but response inconsistent (BX=%04Xh CX=%04Xh DX=%04Xh).\n",
                (unsigned int)r.bx, (unsigned int)r.cx, (unsigned int)r.dx);
        fprintf(out, "  Entry %04X:%04X, SI=%04Xh; capabilities unknown.\n",
                (unsigned int)r.es, (unsigned int)r.di, (unsigned int)r.si);
        return;
    }
    /* Minor version is decimal binary (0x5a = decimal 90), NOT BCD. */
    fprintf(out, "  DPMI %u.%02u host advertised, %s clients.\n",
            major, minor, r.bx & 1u ? "16/32-bit" : "16-bit");
    if (r.bx & 0xfffeu)
        fprintf(out, "  Uninterpreted host flags: %04Xh.\n",
                (unsigned int)(r.bx & 0xfffeu));
    fprintf(out, "  Processor code CL=%02Xh; host private area: %lu bytes.\n",
            cpu, (unsigned long)r.si * 16UL);
    fprintf(out, "  Mode-switch address %04X:%04X (not invoked).\n",
            (unsigned int)r.es, (unsigned int)r.di);
    fputs("  Protected-mode memory and services not tested.\n", out);
}
