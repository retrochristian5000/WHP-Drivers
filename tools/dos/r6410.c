/* R6410.EXE: real-mode Radeon HD 6410D candidate and VBE display test.
 * No resident hooks, bus programming, GPU engine setup or disk writes. */
#include <i86.h>
#include <stdio.h>
#include <string.h>
#include "atom_ports.h"
#include "radeon_hd_6410d.h"
#include "dos_video.h"
#include "vesa_report.h"

static uint8_t controller[WHP_VESA_CONTROLLER_BYTES];
static uint8_t mode_info[WHP_VESA_MODE_BYTES];
static uint16_t row[WHP_DOS_WIDTH];
static uint16_t text_page[80 * 25];

static uint8_t rom_byte(void *ctx, uint32_t offset)
{
    (void)ctx;
    return *(const uint8_t __far *)MK_FP(0xc000u, (uint16_t)offset);
}

/* Match the shadow video ROM against an enabled PCI VGA function.
 * A second display adapter on the bus alone is insufficient. */
static int radeon_present(void)
{
    struct whp_atom_ports ports;
    struct whp_r6410d_pci_id id;
    enum whp_atom_result status;
    union REGS in, out;
    uint16_t bdf;

    status = whp_atom_read_ports(rom_byte, NULL, 0x10000UL, &ports);
    if ((status != WHP_ATOM_OK && status != WHP_ATOM_NO_PORT_TABLE) ||
        ports.vendor != WHP_R6410D_VENDOR_AMD || !ports.device)
        return 0;
    memset(&in, 0, sizeof(in));
    in.w.ax = 0xb101u;
    int86(0x1a, &in, &out);
    if (out.w.cflag || out.h.ah || out.w.dx != 0x4350u || out.w.bx < 0x0200u)
        return 0;
    in.w.ax = 0xb102u;
    in.w.cx = ports.device;
    in.w.dx = ports.vendor;
    int86(0x1a, &in, &out);
    if (out.w.cflag || out.h.ah)
        return 0;
    bdf = out.w.bx;
    in.w.ax = 0xb109u;
    in.w.bx = bdf;
    in.w.di = 0x0au;
    int86(0x1a, &in, &out);
    if (out.w.cflag || out.h.ah)
        return 0;
    id.vendor = ports.vendor;
    id.device = ports.device;
    id.class_code = out.h.ch;
    id.subclass = out.h.cl;
    if (whp_r6410d_identify(&id) == WHP_R6410D_NO_MATCH)
        return 0;
    in.w.di = 4u;
    int86(0x1a, &in, &out);
    if (out.w.cflag || out.h.ah || (out.w.cx & 3u) != 3u)
        return 0;
    printf("Radeon candidate %04X:%04X, PCI bus/devfn %04Xh\n",
           (unsigned)id.vendor, (unsigned)id.device, (unsigned)bdf);
    return 1;
}

static int vbe_info(uint16_t ax, uint16_t mode, void __far *buffer)
{
    union REGS in, out;
    struct SREGS seg;
    memset(&in, 0, sizeof(in));
    segread(&seg);
    in.w.ax = ax;
    in.w.cx = mode;
    seg.es = FP_SEG(buffer);
    in.w.di = FP_OFF(buffer);
    int86x(0x10, &in, &out, &seg);
    return out.w.ax == 0x004fu;
}

static int find_mode(struct whp_dos_video *video)
{
    struct whp_vesa_controller info;
    uint32_t address;
    unsigned i;

    memcpy(controller, "VBE2", 4);
    if (!vbe_info(0x4f00u, 0, controller) ||
        !whp_vesa_read_controller(controller, sizeof(controller), &info) ||
        info.version < 0x0200u)
        return 0;
    /* Keep the controller buffer intact: the list may be inside it.
     * Normalize each far pointer and never cross the 1 MiB boundary. */
    address = ((uint32_t)info.list_segment << 4) + info.list_offset;
    for (i = 0; i < 256u; ++i, address += 2u) {
        uint16_t mode;
        if (address < 0x500UL || address > 0xffffeUL ||
            (address >= 0x9ffffUL && address < 0xc0000UL))
            return 0;
        mode = *(const uint16_t __far *)MK_FP((uint16_t)(address >> 4),
                                               (uint16_t)(address & 15u));
        if (mode == 0xffffu)
            break;
        if (mode < 0x100u || mode > 0x1ffu)
            continue;
        memset(mode_info, 0, sizeof(mode_info));
        if (vbe_info(0x4f01u, mode, mode_info) &&
            whp_dos_video_mode(video, mode, mode_info, sizeof(mode_info),
                               info.memory_64k))
            return 1;
    }
    return 0;
}

static int select_bank(void *ctx, uint16_t bank)
{
    union REGS in, out;
    (void)ctx;
    memset(&in, 0, sizeof(in));
    in.w.ax = 0x4f05u; /* BH=0 set, BL=0 window A */
    in.w.dx = bank;
    int86(0x10, &in, &out);
    return out.w.ax == 0x004fu;
}

static int copy_pixels(void *ctx, uint16_t offset, const uint16_t *pixels,
                       uint16_t count)
{
    (void)ctx;
    _fmemcpy(MK_FP(0xa000u, offset), pixels, count * 2u);
    return 1;
}

static int bars(struct whp_dos_video *video)
{
    static const uint16_t colors[] = {
        0xffffu, 0xffe0u, 0x07ffu, 0x07e0u, 0xf81fu, 0xf800u, 0x001fu, 0
    };
    static const struct whp_dos_window io = { select_bank, copy_pixels, NULL };
    unsigned x, y;
    for (x = 0; x < WHP_DOS_WIDTH; ++x)
        row[x] = colors[x / 80u];
    for (y = 0; y < WHP_DOS_HEIGHT; ++y)
        if (!whp_dos_video_span(video, &io, 0, y, row, WHP_DOS_WIDTH))
            return 0;
    return 1;
}

static int text_mode(void)
{
    union REGS in, out;
    memset(&in, 0, sizeof(in));
    in.h.ah = 0x0fu;
    int86(0x10, &in, &out);
    return (out.h.al & 0x7fu) == 3u && out.h.ah == 80u && !out.h.bh &&
           *(const uint8_t __far *)MK_FP(0x40u, 0x84u) == 24u;
}

static int display_test(struct whp_dos_video *video)
{
    union REGS in, out;
    uint16_t cursor;
    int ok = 0;

    if (!text_mode()) {
        puts("Start from 80x25 color text mode 3, page zero.");
        return 1;
    }
    puts("Eight bars expected. Press a key to return to text mode.");
    fflush(stdout);
    memset(&in, 0, sizeof(in));
    in.h.ah = 3u;
    int86(0x10, &in, &out);
    cursor = out.w.dx;
    _fmemcpy(text_page, MK_FP(0xb800u, 0), sizeof(text_page));

    in.w.ax = 0x4f02u;
    in.w.bx = video->mode; /* banked, BIOS default timing */
    int86(0x10, &in, &out);
    if (out.w.ax == 0x004fu) {
        in.w.ax = 0x4f03u;
        int86(0x10, &in, &out);
        if (out.w.ax == 0x004fu && out.w.bx == video->mode && bars(video)) {
            in.w.ax = 0;
            int86(0x16, &in, &out);
            ok = 1;
        }
    }
    /* A failing mode set can still have changed the screen. */
    memset(&in, 0, sizeof(in));
    in.w.ax = 3u;
    int86(0x10, &in, &out);
    if (!text_mode()) {
        puts("BIOS failed to restore text mode.");
        return 2;
    }
    _fmemcpy(MK_FP(0xb800u, 0), text_page, sizeof(text_page));
    in.w.ax = 0x0200u;
    in.w.dx = cursor;
    int86(0x10, &in, &out);
    if (!ok)
        puts("Video mode or bank switch failed.");
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    struct whp_dos_video video;
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "/TEST") != 0)) {
        puts("R6410 [/TEST]   Default: check only. /TEST: show color bars.");
        return 1;
    }
    if (!radeon_present()) {
        puts("No matching AMD video ROM and enabled Radeon HD 6410D PCI VGA function.");
        return 1;
    }
    if (!find_mode(&video)) {
        puts("No suitable banked VBE 2+ 640x480 RGB565 mode.");
        return 1;
    }
    printf("Mode %03Xh, pitch %u, window %u KiB, step %u KiB\n",
           (unsigned)video.mode, (unsigned)video.pitch,
           (unsigned)video.window_kb, (unsigned)video.gran_kb);
    return argc == 2 ? display_test(&video) : 0;
}
