/* Runs the display driver's own patched pixel copier on the host.
 *
 * "./build win98se-display-build" copies vxd_wram.c and wram.h beside empty
 * stand-ins for the Windows headers, then builds this file. The simulated
 * screen has guard bytes on both sides, so any stray write is caught.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef int BOOL;
#define TRUE 1
#define FALSE 0
#define P_SIZE 4096
#define RoundToPages(n) (((n) + P_SIZE - 1) / P_SIZE)
#define _PageAllocate(pages, a, b, c, d, e, f, g) calloc((pages), P_SIZE)
#define dbg_printf(...) ((void)0)

#include "vxd_wram.c"
#include "vesa_rules.h"

#define GUARD 65536u
#define PIXEL 0x00123456u /* red 12, green 34, blue 56 */

static int show(DWORD mode_w, DWORD mode_h, DWORD bytes, DWORD dst_mode,
                DWORD w, DWORD h, DWORD src_mode)
{
    DWORD pitch = mode_w * bytes + 64, size = pitch * mode_h, i, n, x, y;
    BYTE *memory = malloc(size + 2 * GUARD), *screen = memory + GUARD;
    BYTE *desktop = (BYTE *)wram + WRAM_FB_TOP, *p;
    blit_t blit;
    int good = 1;

    memset(memory, 0xA5, size + 2 * GUARD);
    memset(&blit, 0, sizeof(blit));
    wram->regs.s.width = w;
    wram->regs.s.height = h;
    wram->regs.s.mode = src_mode;
    wram->regs.s.pitch = w * (src_mode == MODE_8 ? 1 : 4);
    for (i = 0; i < w * h; ++i)
        if (src_mode == MODE_8)
            desktop[i] = (BYTE)(i % 251);
        else
            ((DWORD *)(void *)desktop)[i] = PIXEL;
    blit.dst[0].px8 = screen;
    blit.dst_mode = dst_mode;
    blit.dst_w = mode_w;
    blit.dst_h = mode_h;
    blit.dst_pitch = pitch;
    blit.dst_scans = whp_vesa_scale(mode_w, mode_h, w, h);
    blit.dst_padx = (mode_w - blit.dst_scans * w) / 2;
    blit.dst_pady = (mode_h - blit.dst_scans * h) / 2;
    blit.src_ex = w;
    blit.src_ey = h;
    wram_blit(&blit);

    for (i = 0; i < GUARD; ++i)
        if (memory[i] != 0xA5 || memory[GUARD + size + i] != 0xA5)
            good = 0;
    n = blit.dst_scans;
    for (y = 0; y < h && good; y += 7)
        for (x = 0; x < w && good; x += 5) {
            p = screen + (blit.dst_pady + y * n) * pitch +
                (blit.dst_padx + x * n) * bytes;
            if (dst_mode == MODE_8)
                good = p[0] == (y * w + x) % 251;
            else if (dst_mode == MODE_16)
                good = p[0] == 0xAA && p[1] == 0x11;
            else
                good = p[0] == 0x56 && p[1] == 0x34 && p[2] == 0x12;
        }
    free(memory);
    return good;
}

int main(void)
{
    if (!wram_init(8u * 1024u * 1024u))
        return 1;
    if (!show(1024, 768, 4, MODE_32, 1024, 768, MODE_32))
        return 2;
    if (!show(1920, 1080, 4, MODE_32, 640, 480, MODE_32))
        return 3; /* the scaling bug */
    if (!show(800, 600, 3, MODE_24, 800, 600, MODE_32))
        return 4; /* the 24-bit bug */
    if (!show(1024, 768, 2, MODE_16, 800, 600, MODE_32))
        return 5;
    if (!show(640, 480, 1, MODE_8, 640, 480, MODE_8))
        return 6; /* the blank 8-bit screen */
    /* Brightness correction must not change 8-bit color numbers. */
    memset(&wram->gamma, 0, sizeof(wram->gamma));
    wram->regs.s.gamma_enable = 1;
    if (!show(640, 480, 1, MODE_8, 640, 480, MODE_8))
        return 7;
    return 0;
}
