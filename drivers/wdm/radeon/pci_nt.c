/* Windows 2000 and XP: let the system read PCI configuration. */
#include "kernel.h"
#include "whp_wdm_control.h"
#include "whpr3d.h"

#define PCI_CONFIGURATION 4 /* BUS_DATA_TYPE */

int whp_wdm_right_windows(void)
{
    return IoIsWdmVersionAvailable(1, 0x10);
}

uint32_t whpr3d_pci_read(uint32_t devfn, uint32_t offset)
{
    ULONG value = 0xFFFFFFFFuL;
    ULONG slot = (devfn >> 3) | ((devfn & 7) << 5); /* PCI_SLOT_NUMBER */
    if (HalGetBusDataByOffset(PCI_CONFIGURATION, 0, slot, &value, offset, 4) != 4)
        return 0xFFFFFFFFuL;
    return value;
}
