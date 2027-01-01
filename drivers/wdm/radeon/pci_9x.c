/* Windows 98 SE and Me: read PCI configuration through ports CF8h and CFCh.
 *
 * Windows 98 SE does not carry out IRP_MN_READ_CONFIG for PCI devices; see
 * documentation/wdm-98-and-xp.md. These systems use one processor, so turning
 * interrupts off keeps everyone else away from the two ports. That is NOT true
 * on Windows 2000 and XP, which use pci_nt.c; this file refuses to run there.
 */
#include "kernel.h"
#include "whp_wdm_control.h"
#include "whpr3d.h"

int whp_wdm_right_windows(void)
{
    return !IoIsWdmVersionAvailable(1, 0x10);
}

uint32_t whpr3d_pci_read(uint32_t devfn, uint32_t offset)
{
    uint32_t flags, selected, value;
    uint32_t address = 0x80000000uL | (devfn << 8) | (offset & 0xFC);
    __asm__ __volatile__("pushfl; popl %0; cli" : "=r"(flags));
    __asm__ __volatile__("inl %%dx, %%eax" : "=a"(selected) : "d"(0xCF8));
    __asm__ __volatile__("outl %%eax, %%dx" : : "a"(address), "d"(0xCF8));
    __asm__ __volatile__("inl %%dx, %%eax" : "=a"(value) : "d"(0xCFC));
    /* Leave the address port as we found it. */
    __asm__ __volatile__("outl %%eax, %%dx" : : "a"(selected), "d"(0xCF8));
    __asm__ __volatile__("pushl %0; popfl" : : "r"(flags) : "cc");
    return value;
}
