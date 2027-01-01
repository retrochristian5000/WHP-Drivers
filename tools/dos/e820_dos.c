/* OpenWatcom real-mode E820 transport. No 386 opcode before the guard. */
#include <stddef.h>
#include "e820.h"
#include "wide_regs.h"

typedef char check_layout[
    sizeof(void *) == 2 && offsetof(struct whp_e820_reply, continuation) == 0 &&
    offsetof(struct whp_e820_reply, signature) == 4 &&
    offsetof(struct whp_e820_reply, size) == 8 &&
    offsetof(struct whp_e820_reply, flags) == 12 &&
    offsetof(struct whp_e820_reply, bytes) == 14 ? 1 : -1];

static void query386(struct whp_e820_reply *reply);
#pragma aux query386 = \
    "push bp" "push ds" "push es" "push si" \
    "push ds" "pop es" "lea di,[si+14]" \
    0x66 "xor ax,ax" "mov ax,0e820h" \
    0x66 "mov bx,[si]" \
    0x66 "xor cx,cx" "mov cx,24" \
    0x66 "mov dx,4150h" 0x4d 0x53 \
    "stc" "int 15h" "pushf" "pop dx" \
    "pop si" "pop es" "pop ds" "pop bp" "cld" \
    0x66 "mov [si+4],ax" 0x66 "mov [si],bx" \
    0x66 "mov [si+8],cx" "mov [si+12],dx" \
    parm [si] modify exact [ax bx cx dx di]

int whp_e820_query(struct whp_e820_reply *reply)
{
    if (!whp_dos_has_wide_regs())
        return 0;
    query386(reply);
    return 1;
}
