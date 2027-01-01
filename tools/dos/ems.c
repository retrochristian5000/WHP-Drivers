/* LIM EMS Appendix C, Get Interrupt Vector technique. No file/device open,
 * XMS call, page mapping, chipset access or frame memory reads. */
#include "ems.h"
#include <i86.h>
#include <string.h>

enum ems_result {
    EMS_NO_VECTOR, EMS_BAD_VECTOR, EMS_NO_SIGNATURE, EMS_STATUS_ERROR,
    EMS_VERSION_ERROR, EMS_BAD_VERSION, EMS_READY
};

struct ems_info {
    unsigned int segment, offset, status, version;
    unsigned int pages_status, free_pages, total_pages;
    unsigned int frame_status, frame;
};

static int unsafe_address(unsigned long p)
{
    return p < 0x500UL || (p >= 0xa0000UL && p < 0xc0000UL) ||
           p >= 0x100000UL;
}

static int has_signature(unsigned int segment)
{
    /* The device name starts at ES:000A, independent of the ISR offset. */
    const volatile unsigned char __far *p =
        (const volatile unsigned char __far *)MK_FP(segment, 0x000a);
    return p[0] == 'E' && p[1] == 'M' && p[2] == 'M' &&
           p[3] == 'X' && p[4] == 'X' && p[5] == 'X' && p[6] == 'X' &&
           p[7] == '0';
}

static unsigned int query(unsigned int ax, union REGS *out)
{
    union REGS in;
    memset(&in, 0, sizeof(in));
    in.w.ax = ax;
    int86(0x67, &in, out);
    return out->w.ax >> 8;
}

/* Separate from printing so the linked DOS routine can also be exercised
 * with simulated interrupt vectors, including a completely empty vector. */
enum ems_result whp_ems_probe(struct ems_info *info)
{
    union REGS in, out;
    struct SREGS seg;
    unsigned long base;

    memset(info, 0, sizeof(*info));
    memset(&in, 0, sizeof(in));
    segread(&seg);
    seg.es = 0;
    in.w.ax = 0x3567u;
    int86x(0x21, &in, &out, &seg);
    info->segment = seg.es;
    info->offset = out.w.bx;
    if (!info->segment && !info->offset)
        return EMS_NO_VECTOR;
    base = (unsigned long)info->segment << 4;
    if (unsafe_address(base + 10u) || unsafe_address(base + 17u) ||
        unsafe_address(base + info->offset))
        return EMS_BAD_VECTOR;
    if (!has_signature(info->segment))
        return EMS_NO_SIGNATURE;

    info->status = query(0x4000u, &out);
    if (info->status)
        return EMS_STATUS_ERROR;
    /* DOS 6.0 EMM386 AUTO: never issue 42h before a successful 46h. */
    info->status = query(0x4600u, &out);
    if (info->status)
        return EMS_VERSION_ERROR;
    info->version = out.w.ax & 0xffu;
    if (info->version < 0x30u || info->version > 0x99u ||
        (info->version & 15u) > 9u)
        return EMS_BAD_VERSION;

    info->pages_status = query(0x4200u, &out);
    info->free_pages = out.w.bx;
    info->total_pages = out.w.dx;
    info->frame_status = query(0x4100u, &out);
    info->frame = out.w.bx;
    return EMS_READY;
}

int whp_ems_report(FILE *stream)
{
    struct ems_info e;
    enum ems_result result = whp_ems_probe(&e);

    fprintf(stream, "  EMS INT 67h %04X:%04X: ", e.segment, e.offset);
    switch (result) {
    case EMS_NO_VECTOR:
        fputs("no handler, capacity unknown.\n", stream);
        return 0;
    case EMS_BAD_VECTOR:
        fputs("unsafe vector skipped, capacity unknown.\n", stream);
        return 0;
    case EMS_NO_SIGNATURE:
        fputs("no EMMXXXX0 signature, capacity unknown.\n", stream);
        return 0;
    case EMS_STATUS_ERROR:
    case EMS_VERSION_ERROR:
        fprintf(stream, "%s failed (AH=%02Xh).\n",
                result == EMS_STATUS_ERROR ? "status" : "version", e.status);
        return 0;
    case EMS_BAD_VERSION:
        fprintf(stream, "unrecognized version %02Xh.\n", e.version);
        return 0;
    case EMS_READY:
        break;
    }
    fprintf(stream, "LIM %u.%u, ", e.version >> 4, e.version & 15u);
    if (e.frame_status)
        fprintf(stream, "page frame unknown (AH=%02Xh)\n", e.frame_status);
    else if (!e.frame || e.frame > 0xf000u)
        fprintf(stream, "no usable page frame (BX=%04Xh)\n", e.frame);
    else
        fprintf(stream, "page frame segment %04Xh\n", e.frame);

    if (e.pages_status)
        fprintf(stream, "  EMS page counts unknown (AH=%02Xh)\n", e.pages_status);
    else if (e.free_pages > e.total_pages)
        fputs("  EMS inconsistent page counts, capacity unknown.\n", stream);
    else
        fprintf(stream, "  EMS free/total: %u/%u pages (16 KiB), %lu/%lu KiB\n",
                e.free_pages, e.total_pages, 16UL * e.free_pages,
                16UL * e.total_pages);
    return 1;
}
