/* WHP safety rules for choosing and using VESA linear framebuffer modes.
 *
 * Pure arithmetic: no OS calls, BIOS calls or hardware access. Included by
 * the patched VMDisp9x VxD (see patches/vmdisp9x) and by the host tests, so
 * the tests run the same code as the driver.
 * Reference: VESA BIOS Extension (VBE) Core Functions 3.0.
 */
#ifndef WHP_VESA_RULES_H
#define WHP_VESA_RULES_H

#include <stdint.h>

/* Bytes one pixel uses in video memory; 0 for depths the driver can't draw. */
static __inline uint32_t whp_vesa_pixel_bytes(uint32_t bpp)
{
    switch (bpp) {
    case 8:  return 1;
    case 15:
    case 16: return 2;
    case 24: return 3;
    case 32: return 4;
    default: return 0;
    }
}

/* VBE 3.0 gives linear modes their own line length, which may differ from
 * the banked one. Older BIOSes, and those leaving it zero, have one value.
 */
static __inline uint32_t whp_vesa_line_bytes(uint32_t version, uint32_t banked,
                                             uint32_t linear)
{
    return version >= 0x0300u && linear ? linear : banked;
}

/* The driver writes blue lowest and red highest. Refuse a mode that says it
 * is laid out differently. All zero means the BIOS gave no layout.
 */
static __inline int whp_vesa_colors_ok(uint32_t bpp, uint32_t red_at,
                                       uint32_t green_at, uint32_t blue_at)
{
    if (bpp == 8 || (!red_at && !green_at && !blue_at))
        return 1;
    if (bpp == 15)
        return red_at == 10 && green_at == 5 && blue_at == 0;
    if (bpp == 16)
        return red_at == 11 && green_at == 5 && blue_at == 0;
    return red_at == 16 && green_at == 8 && blue_at == 0;
}

/* 1 if every pixel of the mode lies inside the mapped framebuffer. A mode
 * without an address is refused: guessing one could hit another device.
 */
static __inline int whp_vesa_mode_fits(uint32_t width, uint32_t height,
                                       uint32_t bpp, uint32_t line_bytes,
                                       uint32_t address, uint32_t base,
                                       uint32_t mapped)
{
    uint32_t pixel = whp_vesa_pixel_bytes(bpp);

    if (!pixel || !width || !height || width > 0xffffu || height > 0xffffu ||
        line_bytes > 0xffffu || line_bytes < width * pixel)
        return 0;
    if (!address || address < base || address - base >= mapped)
        return 0;
    /* Both factors are below 65,536, so the product cannot overflow. */
    return line_bytes * height <= mapped - (address - base);
}

/* How well a mode serves a request: 4 is exact size in 32-bit, 3 larger in
 * 32-bit, 2 exact size at enough depth, 1 larger at enough depth, 0 unusable.
 */
static __inline int whp_vesa_rank(uint32_t want_w, uint32_t want_h,
                                  uint32_t want_bpp, uint32_t width,
                                  uint32_t height, uint32_t bpp)
{
    int exact = width == want_w && height == want_h;

    if (width < want_w || height < want_h)
        return 0;
    if (bpp == 32)
        return exact ? 4 : 3;
    /* An 8-bit mode stores color numbers, so only 8-bit desktops fit it. */
    if (bpp < want_bpp)
        return 0;
    return exact ? 2 : 1;
}

/* 1 if the candidate beats the best so far (best_w 0 means none yet):
 * better rank, then fewer unused pixels, then the depth nearest the request.
 */
static __inline int whp_vesa_better(uint32_t want_w, uint32_t want_h,
                                    uint32_t want_bpp, uint32_t width,
                                    uint32_t height, uint32_t bpp,
                                    uint32_t best_w, uint32_t best_h,
                                    uint32_t best_bpp)
{
    int rank = whp_vesa_rank(want_w, want_h, want_bpp, width, height, bpp);
    int best = best_w ? whp_vesa_rank(want_w, want_h, want_bpp,
                                      best_w, best_h, best_bpp) : 0;

    if (rank != best)
        return rank > best;
    if (!rank)
        return 0;
    if (width * height != best_w * best_h)
        return width * height < best_w * best_h;
    return bpp < best_bpp;
}

/* Largest whole-number enlargement that stays inside the mode, at least 1. */
static __inline uint32_t whp_vesa_scale(uint32_t mode_w, uint32_t mode_h,
                                        uint32_t want_w, uint32_t want_h)
{
    uint32_t across, down;

    if (!want_w || !want_h)
        return 1;
    across = mode_w / want_w;
    down = mode_h / want_h;
    if (down < across)
        across = down;
    return across ? across : 1;
}

#endif
