/* WHPR3D.SYS: read the Radeon HD 6410D's registers from inside Windows.
 *
 * It never writes to the card, never starts the engine, and is not a display
 * driver. Whatever draws the desktop keeps the card; this only looks.
 * The start, stop and unload rules are the WDM skeleton's (driver.c).
 */
#include "kernel.h"
#include "radeon_hd_6410d.h"
#include "whp_wdm_control.h"
#include "whpr3d.h"

#define MEMORY_ENABLED 2uL          /* PCI command register */
#define NOT_CACHED     0uL          /* MEMORY_CACHING_TYPE */

static int is_ours(uint32_t devfn)
{
    struct whp_r6410d_pci_id id;
    uint32_t word = whpr3d_pci_read(devfn, 0);
    if ((word & 0xFFFF) != WHP_R6410D_VENDOR_AMD) return 0;
    id.vendor = (unsigned short)word;
    id.device = (unsigned short)(word >> 16);
    word = whpr3d_pci_read(devfn, 8);
    id.class_code = (unsigned char)(word >> 24);
    id.subclass = (unsigned char)(word >> 16);
    return whp_r6410d_identify(&id) != WHP_R6410D_NO_MATCH;
}

static uint32_t read_mapped(void *registers, uint32_t reg)
{
    return *(volatile uint32_t *)((char *)registers + reg);
}

static uint32_t survey(struct whpr3d_report *report)
{
    PHYSICAL_ADDRESS address;
    uint32_t devfn, found = 0, low;
    void *registers;
    int i, answered;

    /* This graphics core is part of the processor, so it is on bus 0. */
    for (devfn = 0; devfn < 256; ++devfn)
        if (is_ours(devfn)) {
            report->devfn = devfn;
            ++found;
        }
    if (found != 1) return found ? WHPR3D_NOT_ALONE : WHPR3D_NOT_FOUND;
    for (i = 0; i < 16; ++i)
        report->pci[i] = whpr3d_pci_read(report->devfn, (uint32_t)i * 4);
    if (!(report->pci[1] & MEMORY_ENABLED)) return WHPR3D_MEMORY_OFF;

    /* Registers are in area 2, as in Linux: memory, below 4 GB, 64 KB or more. */
    low = report->pci[6];
    if ((low & 1) || ((low & 6) != 0 && (low & 6) != 4) ||
        ((low & 6) == 4 && report->pci[7]) || (low & 0xFFF0) || low < 0x100000uL)
        return WHPR3D_BAD_ADDRESS;
    address.QuadPart = low & 0xFFFFFFF0uL;
    registers = MmMapIoSpace(address, R3D_SURVEY_SPACE, NOT_CACHED);
    if (!registers) return WHPR3D_NOT_MAPPED;
    answered = r3d_survey_run(read_mapped, registers, report->values);
    MmUnmapIoSpace(registers, R3D_SURVEY_SPACE);
    return answered ? WHPR3D_OK : WHPR3D_SILENT;
}

LONG whp_wdm_control(ULONG code, void *buffer, ULONG room, ULONG *used)
{
    struct whpr3d_report *report = buffer;
    uint32_t *word = buffer;
    unsigned i;
    *used = 0;
    if (code != WHPR3D_CONTROL_SURVEY) return STATUS_INVALID_DEVICE_REQUEST;
    if (room < sizeof(*report)) return STATUS_BUFFER_TOO_SMALL;
    for (i = 0; i < sizeof(*report) / 4; ++i) word[i] = 0;
    report->version = WHPR3D_VERSION;
    report->result = survey(report);
    *used = sizeof(*report);
    return STATUS_SUCCESS;
}
