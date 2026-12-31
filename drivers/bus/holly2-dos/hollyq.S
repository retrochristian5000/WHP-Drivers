/* DOS .COM client for the read-only WHPHLY2 character device. */
.intel_syntax noprefix
.code16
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
    mov cx, 24
    mov dx, offset report
    int 0x21
    jc close_unavailable
    cmp ax, 24
    jne close_unavailable
    cmp dword ptr [report], 0x32594c48
    jne close_unavailable
    cmp word ptr [report+4], 0x1801
    jne close_unavailable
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
    mov ah, 2
    int 0x21
    pop si
    ret
print:
    mov ah, 9
    int 0x21
    ret

device_name: .asciz "WHPHLY2"
heading: .ascii "Holly2 platform snapshot v1; flags=$"
pci_version: .ascii " PCI BIOS version=$"
root: .ascii "\r\n00:00.0 vendor:device/class=$"
lpc: .ascii "\r\n00:14.3 vendor:device/class=$"
candidate: .ascii "\r\nFamily 12h/Hudson candidate; exact HP board NOT confirmed.\r\n$"
unknown: .ascii "\r\nChipset match not established (FFFF = unread).\r\n$"
error_message: .ascii "WHPHLY2 driver absent or incompatible.\r\n$"
.align 2
handle: .word 0
report: .space 24
