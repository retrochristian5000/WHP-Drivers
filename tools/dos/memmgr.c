/* QEMM/old VCPI identity evidence. INT 67h AH=3Fh is shared by
 * QEMM-386 and 386MAX, not a proof of full QPI or vendor identity.
 * RBIL: https://delorie.com/djgpp/doc/rbinter/id/35/74.html
 * DOS character-device names are independently checked with INT 21h. */
#include "memmgr.h"
#include <i86.h>
#include <string.h>

unsigned int whp_memmgr_device_query(const char *name)
{
    union REGS in, out;
    struct SREGS seg;
    const void __far *pointer = (const void __far *)name;
    unsigned int handle, result;

    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    segread(&seg);
    seg.ds = FP_SEG(pointer);
    in.w.dx = FP_OFF(pointer);
    in.w.ax = 0x3d00u; /* Existing device/file, read-only; never create. */
    int86x(0x21, &in, &out, &seg);
    if (out.w.cflag)
        return WHP_MM_UNAVAILABLE;
    handle = out.w.ax;

    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    in.w.ax = 0x4400u;
    in.w.bx = handle;
    int86(0x21, &in, &out);
    if (out.w.cflag)
        result = WHP_MM_QUERY_ERROR;
    else
        result = (out.w.dx & 0x80u) ? WHP_MM_CHARACTER : WHP_MM_FILE;

    /* A failed IOCTL or a regular file still needs its handle closed. */
    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    in.w.ax = 0x3e00u;
    in.w.bx = handle;
    int86(0x21, &in, &out);
    return out.w.cflag ? WHP_MM_CLOSE_ERROR : result;
}

void whp_memmgr_qpi_query(struct whp_memmgr_qpi_reply *reply,
                          unsigned int ems_ready)
{
    union REGS in, out;
    struct SREGS seg;
    unsigned long address;

    memset(reply, 0, sizeof(*reply));
    /* The caller must have validated EMMXXXX0, EMS status and version.
     * Do not call a missing, unsafe or unrecognized INT 67h handler. */
    if (!ems_ready)
        return;
    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    segread(&seg);
    seg.es = 0;
    in.w.ax = 0x3f00u;
    in.w.cx = 0x5145u;
    in.w.dx = 0x4d4du;
    in.w.di = 0u;
    int86x(0x67, &in, &out, &seg);
    reply->ah = out.w.ax >> 8;
    reply->segment = seg.es;
    reply->offset = out.w.di;
    /* This old EMS-style installation query reports status in AH, not CF. */
    if (reply->ah) {
        reply->state = WHP_QPI_NO_REPLY;
        return;
    }
    address = ((unsigned long)seg.es << 4) + out.w.di;
    if (!seg.es || address < 0x500UL ||
        (address >= 0xa0000UL && address < 0xc0000UL) ||
        address >= 0x100000UL) {
        reply->state = WHP_QPI_BAD_POINTER;
        return;
    }
    reply->state = WHP_QPI_COMPATIBLE;
}

static const char *device_status(unsigned int status)
{
    switch (status) {
    case WHP_MM_CHARACTER: return "character device";
    case WHP_MM_FILE: return "file (not device)";
    case WHP_MM_QUERY_ERROR: return "device query failed";
    case WHP_MM_CLOSE_ERROR: return "close failed";
    default: return "not opened";
    }
}

void whp_memmgr_report(FILE *stream, unsigned int ems_ready)
{
    unsigned int qemm, max;
    struct whp_memmgr_qpi_reply qpi;

    whp_memmgr_qpi_query(&qpi, ems_ready);
    qemm = whp_memmgr_device_query("QEMM386$");
    max = whp_memmgr_device_query("386MAX$$");
    fprintf(stream, "  QEMM386$: %s\n", device_status(qemm));
    fprintf(stream, "  386MAX$$: %s\n", device_status(max));
    if (qpi.state == WHP_QPI_COMPATIBLE)
        fprintf(stream, "  QEMM/old VCPI check: %04X:%04X (not called)\n",
                (unsigned int)qpi.segment, (unsigned int)qpi.offset);
    else if (qpi.state == WHP_QPI_NO_REPLY)
        fprintf(stream, "  QEMM/old VCPI check: not confirmed (AH=%02Xh)\n",
                (unsigned int)qpi.ah);
    else if (qpi.state == WHP_QPI_BAD_POINTER)
        fputs("  QEMM/old VCPI check: invalid pointer.\n", stream);
    else
        fputs("  QEMM/old VCPI check: EMS not verified, skipped.\n", stream);

    if (qemm == WHP_MM_CHARACTER && max == WHP_MM_CHARACTER)
        fputs("  Identity: ambiguous; both device names present.\n", stream);
    else if (qemm == WHP_MM_CHARACTER)
        fputs("  Identity evidence: QEMM-named device, not full QPI.\n", stream);
    else if (max == WHP_MM_CHARACTER)
        fputs("  Identity evidence: 386MAX-named device; QPI is not identity.\n", stream);
    else
        fputs("  Identity: unknown; compatibility is not identity.\n", stream);
}
