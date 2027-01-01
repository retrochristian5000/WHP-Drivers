#ifndef WHP_TEST_MEMMGR_I86_H
#define WHP_TEST_MEMMGR_I86_H
#include <stdint.h>
#define __far
#define FP_SEG(p) 0x1234u
#define FP_OFF(p) memmgr_pointer(p)
struct SREGS { uint16_t ds, es; };
union REGS {
    struct { uint16_t ax, bx, cx, dx, di, cflag; } w;
};
uint16_t memmgr_pointer(const void *p);
void segread(struct SREGS *seg);
int int86x(int vector, union REGS *in, union REGS *out, struct SREGS *seg);
int int86(int vector, union REGS *in, union REGS *out);
#endif
