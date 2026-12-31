#include "pci_snapshot.h"
#include <string.h>

static uint16_t read16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read32(const uint8_t *p)
{
    return (uint32_t)read16(p) | ((uint32_t)read16(p + 2u) << 16);
}

const char *whp_piix3_decode_name(enum whp_piix3_decode_state state)
{
    switch (state) {
    case WHP_PIIX3_DECODE_ENABLED: return "enabled";
    case WHP_PIIX3_DECODE_DISABLED: return "disabled";
    default: return "unknown";
    }
}

int whp_piix3_ide_decode(const uint8_t *cfg, size_t size,
                         struct whp_piix3_ide_snapshot *out)
{
    struct whp_piix3_ide_snapshot r;
    unsigned int i;
    if (!cfg || !out || (size != 64u && size != 256u) ||
        read16(cfg) != 0x8086u || read16(cfg + 2u) != 0x7010u)
        return 0;

    memset(&r, 0, sizeof(r));
    r.command = read16(cfg + 4u);
    r.prog_if = cfg[9u];
    /* Intel 290550-001: class 010180h, header layout 0. Report
     * disagreement independently rather than binding by name alone. */
    r.class_contract_ok = (uint8_t)(cfg[0x0bu] == 1u &&
        cfg[0x0au] == 1u && r.prog_if == 0x80u &&
        (cfg[0x0eu] & 0x7fu) == 0u);

    r.io_enabled = (uint8_t)((r.command & 1u) != 0u);
    r.bus_master_enabled = (uint8_t)((r.command & 4u) != 0u);
    r.bmiba_raw = read32(cfg + 0x20u);
    /* BMIBA is a 16-byte I/O aperture. Bits 31:16 and 3:1 are
     * reserved, bit 0 is 1; reset reads 1 with no assigned base. */
    r.bmiba_format_valid = (uint8_t)(r.class_contract_ok &&
        (r.bmiba_raw & (uint32_t)0xffff000fu) == 1u);
    if (r.bmiba_format_valid) {
        r.bmiba_base = (uint16_t)(r.bmiba_raw & 0xfff0u);
        r.bmiba_assigned = (uint8_t)(r.bmiba_base != 0u);
    }

    for (i = 0u; i < 2u; ++i) {
        struct whp_piix3_ide_channel *c = &r.channel[i];
        c->command_port = i == 0u ? 0x1f0u : 0x170u;
        c->control_port = i == 0u ? 0x3f6u : 0x376u;
        c->legacy_irq = (uint8_t)(14u + i);
        if (r.class_contract_ok && size == 256u) {
            c->timing_present = 1u;
            c->idetim = read16(cfg + 0x40u + i * 2u);
            c->expected_decode = r.io_enabled && (c->idetim & 0x8000u) ?
                WHP_PIIX3_DECODE_ENABLED : WHP_PIIX3_DECODE_DISABLED;
        } else if (r.class_contract_ok && !r.io_enabled) {
            /* PCICMD.IOSE alone can rule out decode even without IDETIM. */
            c->expected_decode = WHP_PIIX3_DECODE_DISABLED;
        }
    }
    *out = r;
    return 1;
}
