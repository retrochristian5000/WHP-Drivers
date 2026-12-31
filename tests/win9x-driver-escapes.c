/* Runs the display driver's own Control() from the patched control.c and
 * checks what it answers when Windows asks which extras it supports.
 * It does not show what Windows does with those answers. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define __far
#define __loadds
#define _loadds
#define WINAPI
#define TRUE 1
#define FALSE 0
typedef int32_t LONG;
typedef uint32_t DWORD;
typedef uint16_t WORD, UINT, *LPWORD;
typedef uint8_t BYTE;
typedef int BOOL;
typedef void *LPVOID;
#define _fmemcpy memcpy
#define dbg_printf(...) ((void)0)
#define DD_HAL_VERSION 0x0100
#define DD_VERSION 0x00000200uL
#define QUERYDIBSUPPORT 3073
#define FB_ACCEL_QEMU3DFX 8
#define FB_ACCEL_VMSVGA3D 32
#define FB_ACCEL_VIRGL 131072
#define FB_FORCE_SOFTWARE 256
#define OP_FBHDA_SETUP 0x110B
typedef struct { DWORD dwCommand, dwParam1, dwParam2, dwVersion, dwReserved; } DCICMD_t;
static struct { DWORD flags; } screen, *hda = &screen;
static DWORD hda_linear = 0x12345678;
static int drv_is_p2(void) { return 1; }
static BOOL DDCreateDriverObject(int reset) { (void)reset; return TRUE; }
static DWORD DDHinstance(void) { return 7; }
static BOOL DDGet32BitDriverName(void *out) { strcpy(out, "vmhal9x.dll"); return TRUE; }
static BOOL DDNewCallbackFns(void *in) { (void)in; return TRUE; }
static void DDGetVersion(void *out) { *(DWORD *)out = 1; }
static LONG DIB_Control(void *d, UINT f, void *i, void *o)
{ (void)d; (void)f; (void)i; (void)o; return 0; }
#include "control.c"

static int failures;
static void check(int ok, const char *what)
{
    if (!ok) { ++failures; printf("FAIL %s\n", what); }
}

static LONG supports(WORD what)
{
    return Control(0, QUERYESCSUPPORT, &what, 0);
}

int main(void)
{
    static const DWORD cards[] = {0, FB_ACCEL_QEMU3DFX, FB_ACCEL_VMSVGA3D,
                                  FB_ACCEL_VIRGL, FB_FORCE_SOFTWARE};
    unsigned char out[1024], untouched[1024];
    DCICMD_t dci;
    unsigned i;
    memset(untouched, 0xA5, sizeof(untouched));
    for (i = 0; i < sizeof(cards) / sizeof(cards[0]); ++i) {
        screen.flags = cards[i];
        memcpy(out, untouched, sizeof(out));
        check(supports(OPENGL_GETINFO) == 0, "claims an OpenGL driver that is not packaged");
        check(Control(0, OPENGL_GETINFO, 0, out) == 0 && !memcmp(out, untouched, sizeof(out)),
              "names an OpenGL driver that is not packaged");
    }
    check(supports(OPENGL_CMD) == 0 && supports(WNDOBJ_SETUP) == 0 && supports(0x7777) == 0,
          "unknown escapes must answer 0, not an error");
    check(supports(DCICOMMAND) == DD_HAL_VERSION, "DirectDraw is still offered");
    check(supports(QUERYESCSUPPORT) == 1 && supports(OP_FBHDA_SETUP) == 1, "known escapes");
    memset(&dci, 0, sizeof(dci));
    dci.dwCommand = DDGET32BITDRIVERNAME;
    dci.dwVersion = DD_VERSION;
    check(Control(0, DCICOMMAND, &dci, out) == 1 && !strcmp((char *)out, "vmhal9x.dll"),
          "DirectDraw driver name");
    printf("%s: display driver escapes\n", failures ? "FAIL" : "PASS");
    return failures != 0;
}
