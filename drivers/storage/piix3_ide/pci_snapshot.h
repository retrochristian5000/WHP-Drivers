/* Intel 82371SB PIIX3 PCI IDE read-only observations.
 * No ATA commands, configuration writes, DMA or interrupt acknowledgement.
 */
#ifndef WHP_PIIX3_IDE_PCI_SNAPSHOT_H
#define WHP_PIIX3_IDE_PCI_SNAPSHOT_H
#include <stddef.h>
#include <stdint.h>

enum whp_piix3_decode_state {
    WHP_PIIX3_DECODE_UNKNOWN = 0,
    WHP_PIIX3_DECODE_DISABLED,
    WHP_PIIX3_DECODE_ENABLED
};

struct whp_piix3_ide_channel {
    uint16_t command_port, control_port;
    uint8_t legacy_irq; /* Nominal compatibility IRQ, not actual board routing. */
    uint16_t idetim;
    uint8_t timing_present;
    enum whp_piix3_decode_state expected_decode;
};

struct whp_piix3_ide_snapshot {
    uint16_t command;
    uint8_t prog_if, class_contract_ok;
    uint8_t io_enabled, bus_master_enabled;
    uint32_t bmiba_raw;
    uint8_t bmiba_format_valid, bmiba_assigned;
    uint16_t bmiba_base;
    struct whp_piix3_ide_channel channel[2];
};

/* Accept only 8086:7010 and firmware snapshots of 64 or 256 bytes.
 * Preserve *out on failure, and distinguish missing IDETIM from zero.
 * Register-derived decode predictions are not observations of I/O signals.
 */
int whp_piix3_ide_decode(const uint8_t *cfg, size_t size,
                         struct whp_piix3_ide_snapshot *out);
const char *whp_piix3_decode_name(enum whp_piix3_decode_state state);
#endif
