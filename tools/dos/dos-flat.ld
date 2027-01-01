/* Standalone single-segment DOS images, not C runtime executables.
 * A SYS starts at CS:0000; DOS loads a COM at CS:0100 after the PSP.
 * Reject all extra sections rather than silently losing BSS or allowing
 * the default ELF linker script to page-align data away from the code.
 */
OUTPUT_FORMAT(binary)
OUTPUT_ARCH(i386)
ENTRY(_start)
SECTIONS
{
    .text __dos_origin : { *(.text) }
    .unexpected : { *(.data .bss COMMON) *(*) }
    ASSERT(__dos_origin == 0 || __dos_origin == 0x100,
           "unsupported DOS image origin")
    ASSERT(_start == __dos_origin, "DOS entry not at image start")
    ASSERT(ADDR(.text) == __dos_origin, "wrong DOS image origin")
    ASSERT(SIZEOF(.text) > 0, "empty DOS image")
    ASSERT(SIZEOF(.unexpected) == 0, "unsupported section in DOS flat image")
    ASSERT(ADDR(.text) + SIZEOF(.text) <= 0xff00,
           "DOS image exceeds segment limit")
    PROVIDE(__dos_resident_end = 0);
    /* INIT returns precisely the end of the resident SYS (stack included).
     * No bytes may follow that label or be outside the kept image.
     */
    ASSERT(__dos_origin != 0 ||
           (DEFINED(__dos_resident_end) &&
            __dos_resident_end == ADDR(.text) + SIZEOF(.text)),
           "SYS resident end must equal the flat image end")
}
