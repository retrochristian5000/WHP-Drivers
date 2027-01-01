/* Private host stand-in for the DOS EMS probe. */
#ifndef WHP_TEST_EMS_I86_H
#define WHP_TEST_EMS_I86_H
#include <stdint.h>
#define __far
#define MK_FP(s, o) ems_header((s), (o))
union REGS { struct { uint16_t ax, bx, dx; } w; };
struct SREGS { uint16_t es; };
const unsigned char *ems_header(unsigned int segment, unsigned int offset);
void segread(struct SREGS *seg);
void int86x(int vector, union REGS *in, union REGS *out, struct SREGS *seg);
void int86(int vector, union REGS *in, union REGS *out);
#endif
