#include <conio.h>
#include "ata_probe.h"
#include "wide_regs.h"

/* On a 386+ SMSW exposes protected mode/V86. No privileged writes. */
static unsigned int machine_status(void);
#pragma aux machine_status = 0x0f 0x01 0xe0 value [ax] modify exact [ax]

int whp_ata_dos_real_mode(void)
{
    return whp_dos_has_wide_regs() && !(machine_status() & 1u);
}
static uint8_t read8(void *ctx, uint16_t p)
{
    (void)ctx;
    return (uint8_t)inp(p);
}
static uint16_t read16(void *ctx, uint16_t p)
{
    (void)ctx;
    return (uint16_t)inpw(p);
}
static void write8(void *ctx, uint16_t p, uint8_t v)
{
    (void)ctx;
    outp(p, v);
}
void whp_ata_dos_io(struct whp_ata_io *io)
{
    io->context = 0;
    io->read8 = read8;
    io->read16 = read16;
    io->write8 = write8;
}
