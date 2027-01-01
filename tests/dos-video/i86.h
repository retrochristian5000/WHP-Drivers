/* Private host adapter for the R6410 test only. The video BIOS buffers
 * travel as host pointers in DI. No host interrupts or physical memory. */
#ifndef WHP_VIDEO_TEST_I86_H
#define WHP_VIDEO_TEST_I86_H
#include <stdint.h>
#include <string.h>
#define __far
#define _fmemcpy memcpy
#define MK_FP(s,o) test_pointer((s),(o))
#define FP_SEG(p) 0
#define FP_OFF(p) ((uintptr_t)(p))
struct SREGS { uint16_t es; };
union REGS {
    struct { uint16_t ax, bx, cx, dx, si, cflag; uintptr_t di; } w;
    struct { uint8_t al, ah, bl, bh, cl, ch, dl, dh; } h;
};
static void *test_pointer(unsigned segment, unsigned offset);
static void int86(unsigned vector, union REGS *in, union REGS *out);
static void int86x(unsigned vector, union REGS *in, union REGS *out,
                   struct SREGS *seg);
static void segread(struct SREGS *seg) { seg->es = 0; }
#endif
