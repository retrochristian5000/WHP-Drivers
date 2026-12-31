/* Host tests for the VESA safety rules the display driver uses. */
#include "vesa_rules.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static const uint32_t sizes[][2] = {
    {640, 480}, {800, 600}, {1024, 768}, {1152, 864}, {1280, 720},
    {1280, 800}, {1280, 1024}, {1366, 768}, {1440, 900}, {1600, 900},
    {1600, 1200}, {1680, 1050}, {1920, 1080}, {1920, 1200}, {3840, 2160}
};

static int scaling(void)
{
    unsigned int m, d;

    /* The case that wrote outside the screen: 4x would be 2560x1920. */
    if (whp_vesa_scale(1920, 1080, 640, 480) != 2)
        return 0;
    for (m = 0; m < COUNT(sizes); ++m)
        for (d = 0; d < COUNT(sizes); ++d) {
            uint32_t mode_w = sizes[m][0], mode_h = sizes[m][1];
            uint32_t w = sizes[d][0], h = sizes[d][1];
            uint32_t scale = whp_vesa_scale(mode_w, mode_h, w, h);
            if (!scale)
                return 0;
            if (mode_w < w || mode_h < h)
                continue; /* never chosen by whp_vesa_rank */
            if (scale * w > mode_w || scale * h > mode_h)
                return 0;
            if ((scale + 1) * w <= mode_w && (scale + 1) * h <= mode_h)
                return 0;
        }
    return whp_vesa_scale(640, 480, 0, 0) == 1;
}

static int fitting(void)
{
    const uint32_t base = 0xfd000000u, mapped = 32u * 1024u * 1024u;

    return whp_vesa_mode_fits(1920, 1080, 32, 7680, base, base, mapped) &&
        /* exactly full, then one line too many */
        whp_vesa_mode_fits(1024, 768, 32, 4096, base, base, 4096u * 768u) &&
        !whp_vesa_mode_fits(1024, 769, 32, 4096, base, base, 4096u * 768u) &&
        whp_vesa_mode_fits(3840, 2160, 32, 15360, base, base, mapped) &&
        !whp_vesa_mode_fits(4096, 2160, 32, 16384, base, base, mapped) &&
        /* a mode that starts partway in has less room */
        whp_vesa_mode_fits(640, 480, 32, 2560, base + 4096, base, 2560u * 480u + 4096u) &&
        !whp_vesa_mode_fits(640, 480, 32, 2560, base + 4096, base, 2560u * 480u) &&
        /* no address, below the window, beyond the window */
        !whp_vesa_mode_fits(640, 480, 32, 2560, 0, base, mapped) &&
        !whp_vesa_mode_fits(640, 480, 32, 2560, base - 4096, base, mapped) &&
        !whp_vesa_mode_fits(640, 480, 32, 2560, base + mapped, base, mapped) &&
        /* nonsense from a BIOS */
        !whp_vesa_mode_fits(640, 480, 32, 640, base, base, mapped) &&
        !whp_vesa_mode_fits(640, 480, 4, 80, base, base, mapped) &&
        !whp_vesa_mode_fits(0, 480, 32, 2560, base, base, mapped) &&
        !whp_vesa_mode_fits(65535, 65535, 8, 65535, base, base, mapped);
}

static int choosing(void)
{
    /* Listed so that taking the first large enough mode is wrong. */
    static const uint32_t modes[][3] = {
        {1920, 1080, 32}, {1024, 768, 32}, {800, 600, 16}, {800, 600, 8},
        {640, 480, 32}, {1600, 1200, 24}, {1600, 1200, 16}
    };
    static const uint32_t wanted[][4] = { /* w, h, depth, expected index */
        {640, 480, 16, 4},   /* exact, 32-bit */
        {800, 600, 16, 1},   /* closest larger 32-bit, not 1920x1080 */
        {1280, 1024, 32, 0},
        {1600, 1200, 16, 6}, /* nearest depth */
        {2048, 1536, 16, 7}  /* none */
    };
    unsigned int i, k;

    for (k = 0; k < COUNT(wanted); ++k) {
        unsigned int best = COUNT(modes);
        for (i = 0; i < COUNT(modes); ++i) {
            const uint32_t *b = modes[best < COUNT(modes) ? best : i];
            if (whp_vesa_better(wanted[k][0], wanted[k][1], wanted[k][2],
                                modes[i][0], modes[i][1], modes[i][2],
                                best < COUNT(modes) ? b[0] : 0, b[1], b[2]))
                best = i;
        }
        if (best != wanted[k][3])
            return 0;
    }
    /* A 16-bit desktop cannot be shown through color numbers. */
    return whp_vesa_rank(640, 480, 16, 640, 480, 8) == 0;
}

int main(void)
{
    if (!scaling())
        return 1;
    if (!fitting())
        return 2;
    if (!choosing())
        return 3;
    if (whp_vesa_line_bytes(0x0200, 2560, 4096) != 2560 ||
        whp_vesa_line_bytes(0x0300, 2560, 4096) != 4096 ||
        whp_vesa_line_bytes(0x0300, 2560, 0) != 2560)
        return 4;
    if (!whp_vesa_colors_ok(32, 16, 8, 0) || whp_vesa_colors_ok(32, 0, 8, 16) ||
        !whp_vesa_colors_ok(16, 11, 5, 0) || whp_vesa_colors_ok(16, 10, 5, 0) ||
        !whp_vesa_colors_ok(15, 10, 5, 0) || !whp_vesa_colors_ok(32, 0, 0, 0))
        return 5;
    return 0;
}
