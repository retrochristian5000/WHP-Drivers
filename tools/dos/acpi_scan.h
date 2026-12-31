#ifndef WHP_DOS_ACPI_SCAN_H
#define WHP_DOS_ACPI_SCAN_H

#include <stdint.h>

/* Read one byte of an explicitly admitted firmware-memory window.
 * Return 0 on success, nonzero if the address is unavailable. */
typedef int (*whp_acpi_read_byte)(void *, uint32_t, uint8_t *);

struct whp_acpi_scan {
    uint32_t address;
    uint32_t rsdt;
    uint32_t xsdt_low;
    uint32_t xsdt_high;
    uint32_t length;
    unsigned int revision;
    unsigned int found;
    unsigned int rejected;
    unsigned int unreadable;
    unsigned int ebda_scanned;
};

/* Legacy PC discovery only: BDA EBDA segment and INT 12h boundary
 * are inputs, never trusted as unrestricted physical pointers.
 * No root table pointers are followed. */
void whp_acpi_scan_legacy(whp_acpi_read_byte read, void *context,
                          unsigned int ebda_segment,
                          unsigned int conventional_kb,
                          struct whp_acpi_scan *result);
#endif
