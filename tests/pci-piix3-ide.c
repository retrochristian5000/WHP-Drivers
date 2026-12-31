#include "pci_snapshot.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void set16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value; p[1] = (uint8_t)(value >> 8);
}

static void set32(uint8_t *p, uint32_t value)
{
    set16(p, (uint16_t)value); set16(p + 2, (uint16_t)(value >> 16));
}

static void verify_ports(const struct whp_piix3_ide_snapshot *r)
{
    assert(r->channel[0].command_port == 0x1f0u);
    assert(r->channel[0].control_port == 0x3f6u);
    assert(r->channel[0].legacy_irq == 14u);
    assert(r->channel[1].command_port == 0x170u);
    assert(r->channel[1].control_port == 0x376u);
    assert(r->channel[1].legacy_irq == 15u);
}

int main(int argc, char **argv)
{
    uint8_t cfg[256];
    struct whp_piix3_ide_snapshot r, sentinel;
    unsigned int io, master, primary, secondary;
    memset(cfg, 0, sizeof(cfg));
    if (argc == 2) {
        /* Real emulator-produced reset snapshot, never a physical device. */
        FILE *f = fopen(argv[1], "rb");
        assert(f);
        assert(fread(cfg, 1, sizeof(cfg), f) == sizeof(cfg));
        assert(fgetc(f) == EOF && !ferror(f));
        fclose(f);
        assert(whp_piix3_ide_decode(cfg, sizeof(cfg), &r));
        assert(r.class_contract_ok && r.bmiba_format_valid);
        assert(r.channel[0].timing_present && r.channel[1].timing_present);
        verify_ports(&r);
        printf("QEMU PIIX3 PCI snapshot: command=%04x BMIBA=%08lx primary=%s secondary=%s\n",
               (unsigned)r.command, (unsigned long)r.bmiba_raw,
               whp_piix3_decode_name(r.channel[0].expected_decode),
               whp_piix3_decode_name(r.channel[1].expected_decode));
        return 0;
    }
    assert(argc == 1);
    set16(cfg, 0x8086u); set16(cfg + 2, 0x7010u);
    cfg[9] = 0x80u; cfg[10] = 1u; cfg[11] = 1u;
    set32(cfg + 0x20, 1u);
    assert(whp_piix3_ide_decode(cfg, 256u, &r));
    assert(r.class_contract_ok && !r.io_enabled && !r.bus_master_enabled);
    assert(r.bmiba_format_valid && !r.bmiba_assigned);
    verify_ports(&r);
    for (io = 0; io != 2; ++io)
        for (master = 0; master != 2; ++master)
            for (primary = 0; primary != 2; ++primary)
                for (secondary = 0; secondary != 2; ++secondary) {
                    set16(cfg + 4, (uint16_t)(io | (master << 2)));
                    set16(cfg + 0x40, primary ? 0x8000u : 0u);
                    set16(cfg + 0x42, secondary ? 0x8000u : 0u);
                    assert(whp_piix3_ide_decode(cfg, 256u, &r));
                    assert(r.io_enabled == io && r.bus_master_enabled == master);
                    assert(r.channel[0].expected_decode == (io && primary ?
                           WHP_PIIX3_DECODE_ENABLED : WHP_PIIX3_DECODE_DISABLED));
                    assert(r.channel[1].expected_decode == (io && secondary ?
                           WHP_PIIX3_DECODE_ENABLED : WHP_PIIX3_DECODE_DISABLED));
                    assert(whp_piix3_ide_decode(cfg, 64u, &r));
                    assert(!r.channel[0].timing_present && !r.channel[1].timing_present);
                    assert(r.channel[0].expected_decode == (io ?
                           WHP_PIIX3_DECODE_UNKNOWN : WHP_PIIX3_DECODE_DISABLED));
                }
    set32(cfg + 0x20, 0xc001u);
    assert(whp_piix3_ide_decode(cfg, 256u, &r));
    assert(r.bmiba_assigned && r.bmiba_base == 0xc000u);
    set32(cfg + 0x20, 0x0001c001u);
    assert(whp_piix3_ide_decode(cfg, 256u, &r));
    assert(!r.bmiba_format_valid && !r.bmiba_assigned);
    set32(cfg + 0x20, 0xc003u);
    assert(whp_piix3_ide_decode(cfg, 256u, &r) && !r.bmiba_format_valid);
    cfg[9] = 0x8au;
    assert(whp_piix3_ide_decode(cfg, 256u, &r));
    assert(!r.class_contract_ok && !r.channel[0].timing_present);
    memset(&r, 0x5a, sizeof(r)); memcpy(&sentinel, &r, sizeof(r));
    assert(!whp_piix3_ide_decode(cfg, 63u, &r));
    set16(cfg + 2, 0x7111u); /* PIIX4 is a different model. */
    assert(!whp_piix3_ide_decode(cfg, 256u, &r));
    assert(memcmp(&r, &sentinel, sizeof(r)) == 0);
    puts("PIIX3 IDE snapshot: reset, 16 decode combinations, BMIBA and model isolation passed");
    return 0;
}
