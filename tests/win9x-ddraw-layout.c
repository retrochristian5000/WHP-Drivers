/* The 16-bit driver (OpenWatcom) and vmhal9x.dll (MinGW) share one memory
 * block, each with its own copy of the structure. MinGW writes its numbers
 * out as WHP_LAYOUT lines; OpenWatcom then fails to compile if any differs. */
#ifdef __WATCOMC__
#include "winhack.h"
#include <gdidefs.h>
#include <dibeng.h>
#include "minidrv.h"
#include "ddrawi.h"
#include <stddef.h>
#include "3d_accel.h"
#include "vmdahal.h"
#include "whp_layout.h" /* made from the MinGW output */
#define SAME(name, value) \
    typedef char whp_same_##name[(value) == WHP_LAYOUT_##name ? 1 : -1];
#define BEGIN
#define END
typedef DDHALINFO_t info;
typedef DDHALMODEINFO2_t mode;
typedef VMDAHAL_D3DCAPS_t caps3d;
#else
#include <windows.h>
#include <initguid.h>
#include <stdint.h>
#include <stddef.h>
#include <ddraw.h>
#include <ddrawi.h>
#include "ddrawi_ddk.h"
#include "vmdahal32.h"
#define SAME(name, value) \
    __asm__ volatile("\nWHP_LAYOUT " #name " %c0" : : "i" (value));
#define BEGIN void whp_layout(void) {
#define END }
typedef DDHALINFO info;
typedef DDHALMODEINFO2_t mode;
typedef VMDAHAL_D3DCAPS_t caps3d;
#endif

BEGIN
SAME(shared_block, sizeof(VMDAHAL_t))
SAME(pixel_format, offsetof(VMDAHAL_t, ddpf))
SAME(info, offsetof(VMDAHAL_t, ddHALInfo))
SAME(memory_list, offsetof(VMDAHAL_t, vidMem))
SAME(callbacks, offsetof(VMDAHAL_t, cb32))
SAME(instance, offsetof(VMDAHAL_t, hInstance))
SAME(screen, offsetof(VMDAHAL_t, pFBHDA32))
SAME(modes, offsetof(VMDAHAL_t, modes))
SAME(modes_count, offsetof(VMDAHAL_t, modes_count))
SAME(d3d_global, offsetof(VMDAHAL_t, d3dhal_global))
SAME(d3d_flags, offsetof(VMDAHAL_t, d3dhal_flags))
SAME(d3d_buffers, offsetof(VMDAHAL_t, d3dhal_exebuffcallbacks))
SAME(last_field, offsetof(VMDAHAL_t, invalid))
SAME(info_size, sizeof(info))
SAME(info_caps, offsetof(info, ddCaps))
SAME(info_flags, offsetof(info, dwFlags))
SAME(mode_size, sizeof(mode))
SAME(caps3d_size, sizeof(caps3d))
SAME(cb_blt, offsetof(VMDAHALCB32_t, Blt))
SAME(cb_flags, offsetof(VMDAHALCB32_t, flags))
SAME(screen_size, sizeof(FBHDA_t))
SAME(screen_memory, offsetof(FBHDA_t, vram_pm32))
SAME(screen_bytes, offsetof(FBHDA_t, vram_size_virt))
SAME(screen_system, offsetof(FBHDA_t, system_surface))
END
