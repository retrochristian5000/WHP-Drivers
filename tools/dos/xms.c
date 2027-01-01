/* Report manager evidence independently of the BIOS memory and A20 data.
 * XMS 3.0 sections 00h, 07h, 08h and 88h. No HMA or handle requests. */
#include "xms.h"

static int valid_version(unsigned int version)
{
    unsigned int v;
    if (version < 0x0200u)
        return 0;
    for (v = version; v; v >>= 4)
        if ((v & 15u) > 9u)
            return 0;
    return 1;
}

static void free_memory(FILE *stream, struct whp_xms *r, unsigned int version)
{
    int wide = version >= 0x0300u;
    unsigned int error;

    if (wide) {
        whp_xms_call(r, 0x8800u);
        if ((r->bx & 0xffu) == 0x80u)
            wide = 0;
    }
    if (!wide)
        whp_xms_call(r, 0x0800u);
    error = r->bx & 0xffu;
    fputs(wide ? "  XMS 88h: " : "  XMS 08h (16-bit): ", stream);
    if (error == 0xa0u) {
        fputs("no free blocks", stream);
    } else if (error) {
        fprintf(stream, "free memory unknown (BL=%02Xh)", error);
    } else if (r->ax > r->dx || r->dx > 0x400000UL ||
               (!r->ax && r->dx)) {
        fputs("inconsistent free block sizes", stream);
    } else {
        fprintf(stream, "%lu KiB free, largest block %lu KiB",
                (unsigned long)r->dx, (unsigned long)r->ax);
    }
    fputc('\n', stream);
    /* The highest address can span holes. It remains valid on A0h/81h. */
    if (wide && (!error || error == 0xa0u || error == 0x81u) &&
        r->cx >= 0x100000UL)
        fprintf(stream, "  XMS highest address: %08lXh (not a RAM size)\n",
                (unsigned long)r->cx);
}

void whp_xms_report(FILE *stream)
{
    struct whp_xms r = {0};
    uint32_t address;
    unsigned int version;
    const char *hma;

    if (!whp_xms_find(&r)) {
        fputs("  XMS manager not detected (INT 2Fh/4300h).\n", stream);
        return;
    }
    address = ((uint32_t)r.segment << 4) + r.offset;
    /* Refuse missing, wrapping, vector/BDA or video aperture targets.
     * Managers loaded into upper memory can have a valid entry above BFFFFh. */
    if (!r.segment || address < 0x500UL || address >= 0x100000UL ||
        (address >= 0xa0000UL && address < 0xc0000UL)) {
        fputs("  XMS manager reported an unusable entry point.\n", stream);
        return;
    }

    whp_xms_call(&r, 0);
    version = (unsigned int)r.ax;
    if (!valid_version(version)) {
        fprintf(stream, "  XMS version unrecognized (AX=%04Xh).\n", version);
        return;
    }
    hma = r.dx == 1 ? "present" : r.dx == 0 ? "absent" : "unknown";
    fprintf(stream, "  XMS %X.%02X, revision %04Xh, HMA %s, A20 ",
            version >> 8, version & 0xffu, (unsigned int)r.bx, hma);
    whp_xms_call(&r, 0x0700u);
    if ((r.bx & 0xffu) || r.ax > 1u)
        fprintf(stream, "unknown (AX=%04Xh BL=%02Xh)\n",
                (unsigned int)r.ax, (unsigned int)(r.bx & 0xffu));
    else
        fputs(r.ax ? "enabled\n" : "disabled\n", stream);
    free_memory(stream, &r, version);
}
