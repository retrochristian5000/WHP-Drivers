#ifndef WHP_TEST_DPMI_I86_H
#define WHP_TEST_DPMI_I86_H
#include <stdint.h>
struct SREGS { uint16_t ds, es; };
union REGS {
    struct { uint16_t ax, bx, cx, dx, si, di; } w;
};
void segread(struct SREGS *segments);
int int86x(int vector, union REGS *in, union REGS *out, struct SREGS *segments);
#endif
