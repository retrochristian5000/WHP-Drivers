/* Runs the real vmhal9x.dll (the 32-bit half of the Win9x DirectDraw driver)
 * and compares every picture it makes with a plain pixel-by-pixel reference.
 * No randomness: the same rectangles run in the same order each time.
 * This does not show that Windows 98 SE or DirectDraw itself accepts the DLL. */
#include <windows.h>
#include <initguid.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ddraw.h>
#include <ddrawi.h>
#include "ddrawi_ddk.h"
#include "vmdahal32.h"

enum { W = 40, H = 24, PAD = 8, GUARD = 4096, KEY = 0x5a, SURFACES = 3 };

typedef struct {
    DDRAWI_DDRAWSURFACE_LCL lcl;
    DDRAWI_DDRAWSURFACE_GBL gbl;
    size_t at;                 /* offset in the test memory */
    unsigned w, h, pitch;
} surface;

typedef struct { int l, t, r, b; } box;

static VMDAHAL_t hal;
static FBHDA_t hda;
static unsigned char *real_mem, *model;
static size_t mem_size;
static surface s[SURFACES];    /* 0 = screen, 1 = same size, 2 = other size */
static unsigned bytes;
static int failures, checks;
static LONG (*lock_count)(void), (*lock_lowest)(void);

/* Print only the first failure of each kind, but count them all. */
static void check(int ok, const char *kind, const char *detail)
{
    static const char *seen[32];
    static int kinds;
    int i;
    ++checks;
    if (ok) return;
    ++failures;
    for (i = 0; i < kinds; ++i)
        if (!strcmp(seen[i], kind)) return;
    if (kinds < 32) seen[kinds++] = kind;
    printf("FAIL %s: %s\n", kind, detail);
}

static unsigned get(const unsigned char *base, const surface *p, int x, int y)
{
    unsigned v = 0;
    memcpy(&v, base + p->at + (size_t)y * p->pitch + (size_t)x * bytes, bytes);
    return v;
}

static void put(unsigned char *base, const surface *p, int x, int y, unsigned v)
{
    memcpy(base + p->at + (size_t)y * p->pitch + (size_t)x * bytes, &v, bytes);
}

static void set_up(unsigned bpp)
{
    size_t at = GUARD, i;
    int n;
    bytes = bpp / 8;
    memset(s, 0, sizeof(s));
    for (n = 0; n < SURFACES; ++n) {
        s[n].w = n == 2 ? W + 14 : W;
        s[n].h = n == 2 ? H - 9 : H;
        s[n].pitch = s[n].w * bytes + PAD;
        s[n].at = at;
        s[n].lcl.lpGbl = &s[n].gbl;
        s[n].gbl.fpVidMem = (FLATPTR)(real_mem + at);
        s[n].gbl.lPitch = (LONG)s[n].pitch;
        s[n].gbl.wWidth = (WORD)s[n].w;
        s[n].gbl.wHeight = (WORD)s[n].h;
        at += (size_t)s[n].pitch * s[n].h + GUARD;
    }
    s[0].lcl.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    for (i = 0; i < mem_size; ++i)
        real_mem[i] = (unsigned char)(i * 7 + (i >> 8) * 13 + 1);
    /* Key-colored pixels, for the transparent copies. In 32-bit mode half of
     * them carry a value in the unused top byte. */
    for (n = 0; n < SURFACES; ++n) {
        unsigned x, y;
        for (y = 0; y < s[n].h; ++y)
            for (x = y % 3; x < s[n].w; x += 3)
                put(real_mem, &s[n], (int)x, (int)y,
                    KEY | (bytes == 4 && (x & 1) ? 0x7f000000u : 0));
    }
    memcpy(model, real_mem, mem_size);
    hda.vram_pm32 = real_mem + s[0].at;
    hda.vram_size = hda.vram_size_virt = (DWORD)(mem_size - s[0].at - GUARD);
    hda.width = s[0].w;
    hda.height = s[0].h;
    hda.bpp = bpp;
    hda.pitch = s[0].pitch;
    hda.stride = s[0].pitch * s[0].h;
}

/* The unused bytes after each row may hold anything; all else must match. */
static int same(int dst)
{
    unsigned y;
    for (y = 0; y < s[dst].h; ++y) {
        size_t pad = s[dst].at + (size_t)y * s[dst].pitch + (size_t)s[dst].w * bytes;
        memcpy(model + pad, real_mem + pad, PAD);
    }
    return !memcmp(model, real_mem, mem_size);
}

static DWORD blt(DDHAL_BLTDATA *b, int src, box from, int dst, box to, DWORD flags)
{
    b->lpDDDestSurface = &s[dst].lcl;
    b->lpDDSrcSurface = src < 0 ? NULL : &s[src].lcl;
    b->rDest.left = to.l; b->rDest.top = to.t;
    b->rDest.right = to.r; b->rDest.bottom = to.b;
    b->rSrc.left = from.l; b->rSrc.top = from.t;
    b->rSrc.right = from.r; b->rSrc.bottom = from.b;
    b->dwFlags = flags;
    b->ddRVal = 0x80004005;
    return hal.cb32.Blt(b);
}

static const char *text(int src, box f, int dst, box t, unsigned bpp)
{
    static char line[160];
    sprintf(line, "%u-bit, surface %d (%d,%d)-(%d,%d) to surface %d (%d,%d)-(%d,%d)",
            bpp, src, f.l, f.t, f.r, f.b, dst, t.l, t.t, t.r, t.b);
    return line;
}

static void fills(unsigned bpp)
{
    static const box boxes[] = {
        {0, 0, W, H}, {0, 0, 10, 5}, {0, 0, W, 7}, {0, 0, 9, H},
        {3, 2, 17, 11}, {W - 1, H - 1, W, H}, {0, 4, 12, 9}
    };
    unsigned i;
    int x, y;
    for (i = 0; i < sizeof(boxes) / sizeof(boxes[0]); ++i) {
        DDHAL_BLTDATA b = {0};
        unsigned color = bytes == 1 ? 0xc3 : bytes == 2 ? 0xc33a : 0x00c33a11;
        set_up(bpp);
        b.bltFX.dwFillColor = color;
        check(blt(&b, -1, boxes[i], 0, boxes[i], DDBLT_COLORFILL) == DDHAL_DRIVER_HANDLED
              && b.ddRVal == DD_OK, "fill result", text(0, boxes[i], 0, boxes[i], bpp));
        for (y = boxes[i].t; y < boxes[i].b; ++y)
            for (x = boxes[i].l; x < boxes[i].r; ++x)
                put(model, &s[0], x, y, color);
        check(same(0), "fill picture", text(0, boxes[i], 0, boxes[i], bpp));
    }
}

static DWORD rop = SRCCOPY;    /* how copy() mixes source and target */
static int may_refuse;

static unsigned mix(unsigned src, unsigned dst)
{
    return rop == SRCAND ? src & dst : rop == SRCPAINT ? src | dst
         : rop == SRCINVERT ? src ^ dst : src;
}

/* One copy. The reference reads all source pixels before it writes any. */
static void copy(const char *kind, unsigned bpp, int src, box f, int dst, box t,
                 DWORD flags, DWORD effects)
{
    unsigned *line;
    int sw = f.r - f.l, sh = f.b - f.t, dw = t.r - t.l, dh = t.b - t.t, x, y;
    int keyed = (flags & DDBLT_KEYSRCOVERRIDE) != 0;
    DWORD rc;
    DDHAL_BLTDATA b = {0};
    set_up(bpp);
    b.bltFX.dwROP = rop;
    b.bltFX.dwDDFX = effects;
    b.bltFX.ddckSrcColorkey.dwColorSpaceLowValue = KEY;
    b.bltFX.ddckSrcColorkey.dwColorSpaceHighValue = KEY;
    line = malloc((size_t)(dw * dh) * sizeof(*line));
    for (y = 0; y < dh; ++y)
        for (x = 0; x < dw; ++x) {
            int px = x * sw / dw, py = y * sh / dh;
            if (effects & DDBLTFX_MIRRORLEFTRIGHT) px = sw - 1 - px;
            if (effects & DDBLTFX_MIRRORUPDOWN) py = sh - 1 - py;
            line[y * dw + x] = get(model, &s[src], f.l + px, f.t + py);
        }
    for (y = 0; y < dh; ++y)
        for (x = 0; x < dw; ++x) {
            unsigned v = line[y * dw + x];
            if (!keyed || (bytes == 4 ? v & 0xffffff : v) != KEY)
                put(model, &s[dst], t.l + x, t.t + y,
                    mix(v, get(model, &s[dst], t.l + x, t.t + y)));
        }
    free(line);
    rc = blt(&b, src, f, dst, t, DDBLT_ROP | flags | (effects ? DDBLT_DDFX : 0));
    if (rc == DDHAL_DRIVER_NOTHANDLED) {
        /* Honest where allowed: DirectDraw then draws it itself. */
        check(may_refuse, "refuses work it should do", text(src, f, dst, t, bpp));
        {
            unsigned char *after = malloc(mem_size);
            memcpy(after, real_mem, mem_size);
            set_up(bpp);       /* the picture as it was before the copy */
            check(!memcmp(after, real_mem, mem_size), "draws and refuses", kind);
            free(after);
        }
        check(lock_count() == 0, "refusal leaves the screen locked", kind);
        return;
    }
    check(b.ddRVal == DD_OK, "copy result", text(src, f, dst, t, bpp));
    check(same(dst), kind, text(src, f, dst, t, bpp));
    check(lock_count() == 0, "copy leaves the screen locked", text(src, f, dst, t, bpp));
}

static void copies(unsigned bpp)
{
    static const struct { box f, t; } plain[] = {
        {{0, 0, W, H}, {0, 0, W, H}}, {{0, 0, 11, 6}, {0, 0, 11, 6}},
        {{0, 0, W, 5}, {0, 0, W, 5}}, {{4, 3, 20, 12}, {9, 7, 25, 16}},
        {{0, 0, 12, 9}, {7, 2, 19, 11}}, {{5, 5, 6, 6}, {0, 0, 1, 1}}
    };
    static const struct { box f, t; } scroll[] = {
        {{0, 0, W, H - 4}, {0, 4, W, H}}, {{0, 4, W, H}, {0, 0, W, H - 4}},
        {{0, 0, W - 5, H}, {5, 0, W, H}}, {{5, 0, W, H}, {0, 0, W - 5, H}},
        {{2, 2, 22, 14}, {5, 4, 25, 16}}
    };
    static const struct { box f, t; } stretch[] = {
        {{0, 0, 10, 6}, {0, 0, 20, 12}}, {{3, 0, 13, 6}, {1, 1, 31, 13}},
        {{3, 5, 13, 11}, {1, 1, 31, 13}}, {{20, 6, 50, 15}, {2, 2, 17, 8}},
        {{40, 1, 54, 15}, {0, 0, 28, 20}}
    };
    static const DWORD effects[] = {
        DDBLTFX_MIRRORLEFTRIGHT, DDBLTFX_MIRRORUPDOWN,
        DDBLTFX_MIRRORLEFTRIGHT | DDBLTFX_MIRRORUPDOWN
    };
    static const DWORD rops[] = {SRCAND, SRCPAINT, SRCINVERT};
    unsigned i, e;
    for (i = 0; i < sizeof(plain) / sizeof(plain[0]); ++i) {
        copy("copy picture", bpp, 1, plain[i].f, 0, plain[i].t, 0, 0);
        copy("transparent copy picture", bpp, 1, plain[i].f, 0, plain[i].t,
             DDBLT_KEYSRCOVERRIDE, 0);
        for (e = 0; e < 3; ++e)
            copy("mirrored copy picture", bpp, 1, plain[i].f, 0, plain[i].t, 0, effects[e]);
        copy("mirrored transparent copy picture", bpp, 1, plain[i].f, 0, plain[i].t,
             DDBLT_KEYSRCOVERRIDE, effects[0]);
    }
    for (i = 0; i < sizeof(scroll) / sizeof(scroll[0]); ++i) {
        copy("scroll picture", bpp, 0, scroll[i].f, 0, scroll[i].t, 0, 0);
        may_refuse = 1;
        copy("transparent scroll picture", bpp, 0, scroll[i].f, 0, scroll[i].t,
             DDBLT_KEYSRCOVERRIDE, 0);
        may_refuse = 0;
    }
    for (i = 0; i < sizeof(stretch) / sizeof(stretch[0]); ++i) {
        copy("stretched copy picture", bpp, 2, stretch[i].f, 0, stretch[i].t, 0, 0);
        copy("transparent stretched picture", bpp, 2, stretch[i].f, 0, stretch[i].t,
             DDBLT_KEYSRCOVERRIDE, 0);
        copy("mirrored stretched picture", bpp, 2, stretch[i].f, 0, stretch[i].t,
             0, effects[2]);
    }
    for (e = 0; e < 3; ++e) {
        rop = rops[e];
        for (i = 0; i < sizeof(plain) / sizeof(plain[0]); ++i)
            copy("mixed copy picture", bpp, 1, plain[i].f, 0, plain[i].t, 0, 0);
        for (i = 0; i < sizeof(stretch) / sizeof(stretch[0]); ++i)
            copy("mixed stretched picture", bpp, 2, stretch[i].f, 0, stretch[i].t, 0, 0);
    }
    rop = SRCCOPY;
}

/* The driver cannot do these. It must say so instead of drawing something else. */
static void refusals(unsigned bpp)
{
    static const struct { DWORD flags, effects; const char *what; } no[] = {
        {DDBLT_KEYDESTOVERRIDE, 0, "destination color key"},
        {DDBLT_DDFX, DDBLTFX_ROTATE90, "rotation"},
        {DDBLT_ZBUFFER, 0, "depth-buffer copy"}
    };
    box a = {2, 2, 12, 9};
    unsigned i;
    for (i = 0; i < sizeof(no) / sizeof(no[0]); ++i) {
        DDHAL_BLTDATA b = {0};
        set_up(bpp);
        b.bltFX.dwROP = SRCCOPY;
        b.bltFX.dwDDFX = no[i].effects;
        check(blt(&b, 1, a, 0, a, DDBLT_ROP | no[i].flags) == DDHAL_DRIVER_NOTHANDLED,
              "claims work it does not do", no[i].what);
        check(same(0), "changes the picture when refusing", no[i].what);
        check(lock_count() == 0, "refusal leaves the screen locked", no[i].what);
    }
}

static void flips(unsigned bpp)
{
    DDHAL_FLIPDATA f = {0};
    unsigned x, y;
    set_up(bpp);
    f.lpSurfCurr = &s[0].lcl;
    f.lpSurfTarg = &s[1].lcl;
    f.dwFlags = DDFLIP_NOVSYNC;
    check(hal.cb32.Flip(&f) == DDHAL_DRIVER_HANDLED && f.ddRVal == DD_OK, "flip result", "");
    for (y = 0; y < s[0].h; ++y)
        for (x = 0; x < s[0].w; ++x)
            put(model, &s[0], (int)x, (int)y, get(model, &s[1], (int)x, (int)y));
    check(same(0), "flip picture", "back buffer to screen");
    check(lock_count() == 0, "flip leaves the screen locked", "");
}

static void locks(void)
{
    int n;
    set_up(16);
    for (n = 0; n < 2; ++n) {
        DDHAL_LOCKDATA l = {0};
        DDHAL_UNLOCKDATA u = {0};
        l.lpDDSurface = &s[n].lcl;
        u.lpDDSurface = &s[n].lcl;
        hal.cb32.Lock(&l);
        hal.cb32.Unlock(&u);
        check(lock_count() == 0 && lock_lowest() == 0, "unbalanced screen lock",
              n ? "off-screen surface" : "screen surface");
    }
}

/* Only surfaces in the screen's own format exist; DirectDraw makes the rest. */
static void surfaces(void)
{
    static const DWORD wrong[] = {DDSCAPS_OFFSCREENPLAIN, DDSCAPS_TEXTURE, DDSCAPS_ZBUFFER};
    DDHAL_CANCREATESURFACEDATA can = {0};
    DDHAL_CREATESURFACEDATA make = {0};
    DDSURFACEDESC desc;
    LPDDRAWI_DDRAWSURFACE_LCL list[1];
    unsigned i;
    set_up(16);
    memset(&desc, 0, sizeof(desc));
    can.lpDDSurfaceDesc = &desc;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    check(hal.cb32.CanCreateSurface(&can) == DDHAL_DRIVER_HANDLED && can.ddRVal == DD_OK,
          "surface creation", "refuses the screen format");
    can.bIsDifferentPixelFormat = TRUE;
    for (i = 0; i < 3; ++i) {
        desc.ddsCaps.dwCaps = wrong[i];
        check(hal.cb32.CanCreateSurface(&can) == DDHAL_DRIVER_HANDLED
              && can.ddRVal == DDERR_INVALIDPIXELFORMAT,
              "surface creation", "accepts another format");
    }
    /* DirectDraw takes the memory; the driver only states size and line length. */
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    desc.ddpfPixelFormat.dwFlags = DDPF_RGB;
    list[0] = &s[2].lcl;
    make.lpDDSurfaceDesc = &desc;
    make.lplpSList = list;
    make.dwSCnt = 1;
    check(hal.cb32.CreateSurface(&make) == DDHAL_DRIVER_HANDLED && make.ddRVal == DD_OK
          && s[2].gbl.fpVidMem == DDHAL_PLEASEALLOC_BLOCKSIZE
          && s[2].gbl.dwBlockSizeX == s[2].pitch * s[2].h && s[2].gbl.dwBlockSizeY == 1
          && desc.lPitch == (LONG)s[2].pitch && (desc.dwFlags & DDSD_PITCH),
          "surface creation", "wrong size or line length");
}

int main(void)
{
    static const unsigned depths[] = {8, 16, 24, 32};
    DWORD (WINAPI *init)(void *);
    void (*attach)(void *);
    HMODULE dll, stub;
    unsigned i;

    mem_size = 64 * 1024;
    real_mem = malloc(mem_size);
    model = malloc(mem_size);
    stub = LoadLibraryA("vmdisp9x.dll");
    dll = LoadLibraryA("vmhal9x.dll");
    if (!stub || !dll || !real_mem || !model) {
        printf("FAIL setup: vmhal9x.dll or its helper did not load\n");
        return 2;
    }
    attach = (void (*)(void *))(void *)GetProcAddress(stub, "stub_attach");
    lock_count = (LONG (*)(void))(void *)GetProcAddress(stub, "stub_lock_count");
    lock_lowest = (LONG (*)(void))(void *)GetProcAddress(stub, "stub_lock_lowest");
    init = (DWORD (WINAPI *)(void *))(void *)GetProcAddress(dll, "DriverInit");
    if (!attach || !lock_count || !lock_lowest || !init) return 2;

    set_up(16);
    hda.cb = sizeof(hda);
    attach(&hda);
    hal.dwSize = sizeof(hal);
    hal.pFBHDA32 = &hda;
    hal.modes_count = hal.custom_mode_id = 1;
    hal.modes[0].dwWidth = W;
    hal.modes[0].dwHeight = H;
    hal.modes[0].dwBPP = 16;
    check(init(&hal) == 1, "startup", "DriverInit failed");
    check(hal.cb32.flags & 1, "startup", "not marked as the primary display");
    check(!hal.d3dhal_global && !hal.d3dhal_callbacks && !hal.cb32.GetDriverInfo
          && !hal.d3dhal_flags.ddscaps, "claims Direct3D hardware",
          "no 3D library is in this package");
    if (!hal.cb32.Blt || !hal.cb32.Flip || !hal.cb32.Lock || !hal.cb32.Unlock
        || !hal.cb32.CanCreateSurface || !hal.cb32.CreateSurface) return 2;

    for (i = 0; i < 4; ++i) {
        fills(depths[i]);
        copies(depths[i]);
        refusals(depths[i]);
        flips(depths[i]);
    }
    locks();
    surfaces();
    printf("%s: %d checks, %d failed\n", failures ? "FAIL" : "PASS", checks, failures);
    return failures != 0;
}
