/* DOS .COM client for the read-only WHPHLY2 character device. */
.intel_syntax noprefix
.code16
.arch i386
.section .text
.global _start
_start:
    push cs
    pop ds
    cld
    mov dx, offset device_name
    mov ax, 0x3d00
    int 0x21
    jc unavailable
    mov bx, ax
    mov [handle], bx
    mov ax, 0x4400
    int 0x21
    jc close_unavailable
    test dx, 0x80               /* never treat a disk file as the driver */
    jz close_unavailable
    mov bx, [handle]
    mov ax, 0x4402
    mov cx, 248
    mov dx, offset report
    int 0x21
    jc close_unavailable
    cmp dword ptr [report], 0x32594c48
    jne close_unavailable
    cmp ax, 248
    je validate_v2
    cmp ax, 24
    jne close_unavailable
    cmp word ptr [report+4], 0x1801
    jne close_unavailable
    jmp validated
validate_v2:
    cmp word ptr [report+4], 0xf802
    jne close_unavailable
    cmp word ptr [report+25], 0x140b
    jne close_unavailable
validated:
    call close_device
    mov dx, offset heading
    call print
    mov al, [report+6]
    call hex_byte
    mov dx, offset pci_version
    call print
    mov ax, [report+8]
    call hex_word
    mov dx, offset root
    call print
    mov si, offset report+10
    call print_function
    mov dx, offset lpc
    call print
    mov si, offset report+16
    call print_function
    test byte ptr [report+6], 8
    jz not_match
    mov dx, offset candidate
    jmp end_report
not_match:
    mov dx, offset unknown
end_report:
    call print
    cmp byte ptr [report+4], 2
    jne query_done
    mov dx, offset ports_heading
    call print
    mov al, [report+24]
    call hex_byte
    mov si, offset report+28
    mov bp, 11
port_loop:
    mov dx, offset port_line
    call print
    mov al, [si]
    call hex_byte
    mov dx, offset port_flags
    call print
    mov al, [si+1]
    call hex_byte
    test byte ptr [si+1], 1
    jz next_port
    mov dx, offset identity
    call print
    push si
    add si, 2
    call print_function
    pop si
    test byte ptr [si+1], 4
    jz no_buses
    mov dx, offset bus_line
    call print
    mov al, [si+8]
    call hex_byte
    mov dl, '/'
    call putchar
    mov al, [si+9]
    call hex_byte
    mov dl, '/'
    call putchar
    mov al, [si+10]
    call hex_byte
no_buses:
    test byte ptr [si+1], 0x10
    jz next_port
    mov dx, offset link_line
    call print
    mov ax, [si+12]
    call hex_word
    mov dx, offset speed_line
    call print
    mov al, [si+12]
    and al, 0x0f
    call hex_byte
    mov dx, offset width_line
    call print
    mov ax, [si+12]
    shr ax, 4
    and al, 0x3f
    call hex_byte
    mov dx, offset dll_line
    call print
    mov dl, '?'
    test byte ptr [si+1], 0x20
    jz display_dll
    mov dl, '0'
    test word ptr [si+12], 0x2000
    jz display_dll
    mov dl, '1'
display_dll:
    call putchar
    test byte ptr [si+1], 0x40
    jz next_port
    test byte ptr [si+1], 0x80
    jnz ext_raw
    mov dx, offset ext_no
    call print
    jmp next_port
ext_raw:
    mov dx, offset ext_line
    call print
    mov ax, [si+18]
    call hex_word
    mov ax, [si+16]
    call hex_word
next_port:
    add si, 20
    dec bp
    jnz port_loop
    mov dx, offset newline
    call print
query_done:
    mov ax, 0x4c00
    int 0x21

close_unavailable:
    call close_device
unavailable:
    mov dx, offset error_message
    call print
    mov ax, 0x4c01
    int 0x21

close_device:
    mov bx, [handle]
    mov ah, 0x3e
    int 0x21
    ret
print_function:
    lodsw
    call hex_word
    mov dl, ':'
    call putchar
    lodsw
    call hex_word
    mov dl, '/'
    call putchar
    lodsw
    call hex_word
    ret
hex_word:
    push ax
    mov al, ah
    call hex_byte
    pop ax
    /* Fall through for low byte. */
hex_byte:
    push ax
    shr al, 4
    call hex_nibble
    pop ax
    and al, 0x0f
hex_nibble:
    cmp al, 10
    jb digit
    add al, 'A' - 10
    jmp emit
digit:
    add al, '0'
emit:
    mov dl, al
putchar:
    push si
    push bp
    mov ah, 2
    int 0x21
    pop bp
    pop si
    ret
print:
    push si
    push bp
    mov ah, 9
    int 0x21
    pop bp
    pop si
    ret

device_name: .asciz "WHPHLY2"
heading: .ascii "Holly2 platform snapshot; flags=$"
pci_version: .ascii " PCI BIOS version=$"
root: .ascii "\r\n00:00.0 vendor:device/class=$"
lpc: .ascii "\r\n00:14.3 vendor:device/class=$"
candidate: .ascii "\r\nFamily 12h/Hudson candidate; exact HP board NOT confirmed.\r\n$"
unknown: .ascii "\r\nChipset match not established (FFFF = unread).\r\n$"
ports_heading: .ascii "PCIe candidate devfn (bus 0), flags (hex); BIOS support=$"
port_line: .ascii "\r\n  devfn=$"
port_flags: .ascii " flags=$"
identity: .ascii " id/class=$"
bus_line: .ascii " buses=$"
link_line: .ascii " LinkStatus=$"
speed_line: .ascii " speed-code=$"
width_line: .ascii " width(hex)=$"
dll_line: .ascii " DLL-active=$"
ext_no: .ascii " ext=unavailable$"
ext_line: .ascii " ext100(raw)=$"
newline: .ascii "\r\n$"
error_message: .ascii "WHPHLY2 driver absent or incompatible.\r\n$"
.align 2
handle: .word 0
report: .space 248
