/* Only the OpenWatcom register fields needed by the A20 query tests. */
#ifndef WHP_TEST_A20_I86_H
#define WHP_TEST_A20_I86_H
#include <stdint.h>
#define INTR_CF 1u
struct SREGS { uint16_t ds, es; };
union REGPACK {
    struct { uint16_t ax, bx, cx, dx, ds, es, flags; } w;
};
void segread(struct SREGS *segments);
void intrf(int vector, union REGPACK *regs);
#endif
