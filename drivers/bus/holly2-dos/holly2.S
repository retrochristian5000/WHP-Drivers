/* Read-only MS-DOS character device. 386+ real mode; no DOS calls in driver.
 * Source: AMD 41131 Rev 3.02 Table 71; Microsoft DOS 3.3 driver packets.
 * No PCI configuration writes, IRQ hooks, MMIO, or board initialization.
 */
.intel_syntax noprefix
.code16
.section .text
.global _start
_start:
    .long 0xffffffff
    .word 0xc800                 /* character, IOCTL, open/close */
    .word strategy, interrupt
    .ascii "WHPHLY2 "

strategy:
    mov cs:[request_off], bx
    mov cs:[request_seg], es
    retf

interrupt:
    /* DOS has only a small stack. Save AX and FLAGS there, switch to ours
     * before saving the rest or calling the PCI BIOS. */
    pushf
    cli
    push ax
    mov ax, ss
    mov cs:[saved_ss], ax
    mov cs:[saved_sp], sp
    mov ax, cs
    mov ss, ax
    mov sp, offset stack_top
    pushad
    push ds
    push es
    push fs
    push gs
    push cs
    pop ds
    mov es, [saved_ss]
    mov bx, [saved_sp]
    push word ptr es:[bx+2]
    popf
    cld

    les bx, [request_off]
    cmp bx, 0xfffb              /* status word must fit */
    ja finish
    cmp byte ptr es:[bx], 5
    jb finish
    cmp bx, 0xfff3              /* complete common packet must fit */
    ja bad_length
    cmp byte ptr es:[bx], 13
    jb bad_length
    mov al, es:[bx+2]
    cmp al, 0
    je init
    cmp al, 3
    je ioctl_input
    cmp al, 4
    je stream_eof
    cmp al, 8
    je reject_output
    cmp al, 9
    je reject_output
    cmp al, 12
    je reject_output
    cmp al, 5
    je no_input
    cmp al, 6
    je done
    cmp al, 7
    je done
    cmp al, 10
    je done
    cmp al, 11
    je done
    cmp al, 13
    je done
    cmp al, 14
    je done
    mov ax, 0x8103              /* unsupported command */
    jmp status
bad_length:
    mov ax, 0x8105
    jmp status

init:
    cmp bx, 0xffe9              /* 23-byte INIT packet */
    ja bad_length
    cmp byte ptr es:[bx], 23
    jb bad_length
    call collect
    les bx, [request_off]
    mov byte ptr es:[bx+13], 0   /* no logical block units */
    mov word ptr es:[bx+14], offset stack_top
    mov word ptr es:[bx+16], cs
    jmp done

/* Report through DOS IOCTL input (INT 21h AX=4402h). Never stream a
 * binary record via ordinary cooked reads. */
ioctl_input:
    call count_pointer
    jc bad_length
    mov cx, es:[bx+18]
    mov word ptr es:[bx+18], 0
    cmp cx, report_end - report
    jb bad_length
    mov di, es:[bx+14]
    cmp di, 0x10000 - (report_end - report)
    ja bad_length
    mov es, es:[bx+16]
    mov si, offset report
    mov cx, report_end - report
    rep movsb
    les bx, [request_off]
    mov word ptr es:[bx+18], report_end - report
    jmp done
stream_eof:
    call count_pointer
    jc bad_length
    mov word ptr es:[bx+18], 0
    jmp done
reject_output:
    call count_pointer
    jc bad_length
    mov word ptr es:[bx+18], 0
    mov ax, 0x8100              /* write protected */
    jmp status
count_pointer:
    cmp bx, 0xffec
    ja count_invalid
    cmp byte ptr es:[bx], 20
    jb count_invalid
    clc
    ret
count_invalid:
    stc
    ret
no_input:
    mov ax, 0x0300              /* no ordinary stream data */
    jmp status
done:
    mov ax, 0x0100
status:
    mov es:[bx+3], ax
finish:
    cli
    pop gs
    pop fs
    pop es
    pop ds
    popad
    mov ax, cs:[saved_ss]
    mov ss, ax
    mov sp, cs:[saved_sp]
    pop ax
    popf
    retf

/* Snapshot during INIT only. Validity bits distinguish unavailable or
 * unreadable functions from a successfully read but different chipset.
 * A Family 12h + Hudson match is NOT proof of the HP board's identity. */
collect:
    mov byte ptr [report_flags], 0
    mov byte ptr [last_bus], 0xff
    mov word ptr [bios_version], 0xffff
    mov si, offset root_fields
    call clear_function
    mov si, offset lpc_fields
    call clear_function
    mov ax, 0xb101
    xor edx, edx
    stc
    push ds
    push es
    int 0x1a
    pop es
    pop ds
    jc collect_done
    test ah, ah
    jne collect_done
    cmp edx, 0x20494350          /* full "PCI " signature */
    jne collect_done
    or byte ptr [report_flags], 1
    mov [bios_version], bx
    mov [last_bus], cl
    xor bx, bx                  /* 00:00.0 APU root */
    mov si, offset root_fields
    call read_function
    jc try_lpc
    or byte ptr [report_flags], 2
try_lpc:
    mov bx, 0x00a3              /* 00:14.3 Hudson LPC */
    mov si, offset lpc_fields
    call read_function
    jc collect_done
    or byte ptr [report_flags], 4
    cmp byte ptr [report_flags], 7
    jne collect_done
    cmp word ptr [root_fields], 0x1022
    jne collect_done
    cmp word ptr [root_fields+2], 0x1705
    jne collect_done
    cmp word ptr [root_fields+4], 0x0600
    jne collect_done
    cmp word ptr [lpc_fields], 0x1022
    jne collect_done
    cmp word ptr [lpc_fields+2], 0x780e
    jne collect_done
    cmp word ptr [lpc_fields+4], 0x0601
    jne collect_done
    or byte ptr [report_flags], 8
collect_done:
    ret
read_function:
    xor di, di
    call read_word
    jc failed_function
    cmp cx, 0xffff
    je failed_function
    test cx, cx
    jz failed_function
    mov [si], cx
    mov di, 2
    call read_word
    jc failed_function
    cmp cx, 0xffff
    je failed_function
    mov [si+2], cx
    mov di, 0x0a
    call read_word
    jc failed_function
    mov [si+4], cx
    clc
    ret
failed_function:
    call clear_function
    stc
    ret
clear_function:
    mov word ptr [si], 0xffff
    mov word ptr [si+2], 0xffff
    mov word ptr [si+4], 0xffff
    ret
read_word:
    push bx
    push si
    push di
    push ds
    push es
    xor cx, cx
    mov ax, 0xb109
    stc
    int 0x1a
    pop es
    pop ds
    pop di
    pop si
    pop bx
    jc word_failed
    test ah, ah
    jnz word_failed
    clc
    ret
word_failed:
    stc
    ret

.align 2
request_off: .word 0
request_seg: .word 0
saved_ss: .word 0
saved_sp: .word 0
report:
    .ascii "HLY2"
    .byte 1, report_end - report
report_flags: .byte 0
last_bus: .byte 0xff
bios_version: .word 0xffff
root_fields: .word 0xffff, 0xffff, 0xffff
lpc_fields: .word 0xffff, 0xffff, 0xffff
    .word 0                     /* reserved */
report_end:
.align 16
    .space 2048
stack_top:
