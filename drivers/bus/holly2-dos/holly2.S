/* Read-only MS-DOS character device. 386+ real mode; no DOS calls in driver.
 * Source: AMD 41131 Rev 3.02 Table 71; Microsoft DOS 3.3 driver packets.
 * No PCI configuration writes, IRQ hooks, MMIO, or board initialization.
 */
.intel_syntax noprefix
.code16
.arch i386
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
    mov dx, report_end - report
    cmp cx, report_v2_end - report
    jb ioctl_length
    mov dx, report_v2_end - report
ioctl_length:
    mov di, es:[bx+14]
    mov ax, di
    add ax, dx
    jnc ioctl_copy
    test ax, ax                  /* exact segment end is permitted */
    jnz bad_length
ioctl_copy:
    cmp dx, report_end - report
    je ioctl_v1
    mov word ptr [report+4], (report_v2_end - report) * 256 + 2
ioctl_v1:
    mov es, es:[bx+16]
    mov si, offset report
    mov cx, dx
    rep movsb
    mov word ptr [report+4], (report_end - report) * 256 + 1
    les bx, [request_off]
    mov es:[bx+18], dx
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
    mov byte ptr [bios_support], 0xff
    call clear_ports
    mov byte ptr [last_bus], 0xff
    mov word ptr [bios_version], 0xffff
    mov si, offset root_fields
    call clear_function
    mov si, offset lpc_fields
    call clear_function
    mov ax, 0xb101
    xor edx, edx
    xor ecx, ecx
    stc
    push ds
    push es
    int 0x1a
    pop es
    pop ds
    cld
    jc collect_done
    test ah, ah
    jne collect_done
    cmp edx, 0x20494350          /* full "PCI " signature */
    jne collect_done
    or byte ptr [report_flags], 1
    mov [bios_version], bx
    mov [last_bus], cl
    cmp bx, 0x0300
    jb read_root
    mov [bios_support], ch
    test ch, 1                  /* PCI 3+ advertises conventional access */
    jz collect_done
read_root:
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
    call collect_ports
    ret

/* Report v2 has 11 fixed BDF records. Probe each family independently
 * only after verifying the corresponding host/LPC identity. */
clear_ports:
    mov si, offset ports
clear_next:
    mov byte ptr [si+1], 0
    mov dword ptr [si+2], 0xffffffff
    mov word ptr [si+6], 0xffff
    mov word ptr [si+8], 0xffff
    mov byte ptr [si+10], 0xff
    mov byte ptr [si+11], 0
    mov dword ptr [si+12], 0
    mov dword ptr [si+16], 0xffffffff
    add si, 20
    cmp si, offset report_v2_end
    jb clear_next
    ret
collect_ports:
    mov si, offset ports
    mov bp, 7
    test byte ptr [report_flags], 2
    jz fch_ports
    cmp word ptr [root_fields], 0x1022
    jne fch_ports
    cmp word ptr [root_fields+2], 0x1705
    jne fch_ports
    cmp word ptr [root_fields+4], 0x0600
    jne fch_ports
apu_loop:
    call read_port
    add si, 20
    dec bp
    jnz apu_loop
fch_ports:
    mov si, offset fch_port_records
    mov bp, 4
    test byte ptr [report_flags], 4
    jz ports_done
    cmp word ptr [lpc_fields], 0x1022
    jne ports_done
    cmp word ptr [lpc_fields+2], 0x780e
    jne ports_done
    cmp word ptr [lpc_fields+4], 0x0601
    jne ports_done
fch_loop:
    call read_port
    add si, 20
    dec bp
    jnz fch_loop
ports_done:
    ret
read_port:
    movzx bx, byte ptr [si]
    push si
    add si, 2
    call read_function
    pop si
    jc port_done
    or byte ptr [si+1], 1       /* complete identity */
    cmp word ptr [si+2], 0x1022
    jne port_done
    cmp word ptr [si+6], 0x0604
    jne port_done
    mov ax, bx
    cmp bx, 0x40
    ja fch_identity
    shr ax, 3
    add ax, 0x1705
    jmp compare_id
fch_identity:
    and ax, 3
    add ax, 0x43a0
compare_id:
    cmp [si+4], ax
    jne port_done
    mov di, 0x0e
    call read_word
    jc port_done
    and cl, 0x7f
    cmp cl, 1
    jne port_done
    or byte ptr [si+1], 2       /* exact ID/BDF and type-1 header */
    mov di, 0x18
    call read_word
    jc scan_caps
    mov [si+8], cx
    mov di, 0x1a
    call read_word
    jc clear_bus
    mov [si+10], cl
    or byte ptr [si+1], 4
    jmp scan_caps
clear_bus:
    mov word ptr [si+8], 0xffff
scan_caps:
    mov di, 6
    call read_word
    jc port_done
    test cx, 0x10
    jz port_done
    mov di, 0x34
    call read_word
    jc port_done
    movzx di, cl
    mov dword ptr [visited], 0
    mov dword ptr [visited+4], 0
    mov byte ptr [cap_candidate], 0
cap_loop:
    cmp di, 0x40
    jb port_done
    cmp di, 0xfc
    ja port_done
    test di, 3
    jnz port_done
    mov ax, di
    shr ax, 2
    bts word ptr [visited], ax
    jc port_done                /* loop/repeated pointer */
    call read_word
    jc port_done
    test cl, cl
    jz port_done
    cmp cl, 0xff
    je port_done
    cmp cl, 0x10
    jne cap_next
    cmp byte ptr [cap_candidate], 0
    jne port_done                /* ambiguous duplicate PCIe capability */
    mov ax, di
    mov [cap_candidate], al
cap_next:
    movzx di, ch
    test di, di
    jnz cap_loop
    or byte ptr [si+1], 8       /* entire list successfully terminated */
    movzx di, byte ptr [cap_candidate]
    test di, di
    jz port_done
    mov ax, di
    mov [si+11], al
    cmp di, 0xec
    ja port_done
    add di, 2
    call read_word
    jc port_done
    test cl, 0x0f
    jz port_done
    and cl, 0xf0
    cmp cl, 0x00
    je link_data
    cmp cl, 0x10
    je link_data
    cmp cl, 0x40
    jb port_done
    cmp cl, 0x80
    ja port_done
link_data:
    add di, 0x0c                /* capability +0Eh, high Link Cap word */
    call read_word
    jc port_done
    mov [si+14], cx
    add di, 4                   /* capability +12h Link Status */
    call read_word
    jc clear_link
    mov [si+12], cx
    or byte ptr [si+1], 0x10
    test word ptr [si+14], 0x10  /* Link Cap bit 20: DLL Active valid */
    jz extended
    or byte ptr [si+1], 0x20
extended:
    /* PCI Firmware 3.0 section 2.7.2: post-POST firmware may decline.
     * Never send extended DI to a 2.x BIOS or an unverified PCIe port.
     * The first dword is evidence only, not a walked extended chain. */
    cmp word ptr [bios_version], 0x0300
    jb port_done
    test byte ptr [bios_support], 2
    jz port_done
    or byte ptr [si+1], 0x40
    mov di, 0x8100              /* bit15 + extended offset 100h */
    mov ax, 0xb10a
    call read_config
    jc port_done
    mov [si+16], ecx
    or byte ptr [si+1], 0x80
    ret
clear_link:
    mov word ptr [si+14], 0
port_done:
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
    mov ax, 0xb109
read_config:
    push bx
    push si
    push di
    push bp
    push dx
    push ds
    push es
    xor ecx, ecx
    stc
    int 0x1a
    pop es
    pop ds
    pop dx
    pop bp
    pop di
    pop si
    pop bx
    cld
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
bios_support: .byte 0xff
    .byte 11, 20, 0
ports:
    .byte 0x10
    .space 19
    .byte 0x18
    .space 19
    .byte 0x20
    .space 19
    .byte 0x28
    .space 19
    .byte 0x30
    .space 19
    .byte 0x38
    .space 19
    .byte 0x40
    .space 19
fch_port_records:
    .byte 0xa8
    .space 19
    .byte 0xa9
    .space 19
    .byte 0xaa
    .space 19
    .byte 0xab
    .space 19
report_v2_end:
visited: .space 8
cap_candidate: .byte 0
.align 16
    .space 2048
.global __dos_resident_end
stack_top:
__dos_resident_end:
