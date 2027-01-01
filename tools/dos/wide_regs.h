#ifndef WHP_DOS_WIDE_REGS_H
#define WHP_DOS_WIDE_REGS_H
/* NT is fixed on 8086/286 in real mode. Check whether FLAGS bit 14 can
 * change and immediately restore the saved flags. A masked bit in a VDM
 * simply selects the 16-bit query. No 386 instructions in this test. */
static unsigned int whp_dos_has_wide_regs(void);
#pragma aux whp_dos_has_wide_regs = \
    "pushf" "pop dx" "mov ax,dx" "xor ax,4000h" \
    "push ax" "popf" "pushf" "pop ax" "push dx" "popf" \
    "xor ax,dx" "and ax,4000h" \
    value [ax] modify exact [ax dx]

#endif
