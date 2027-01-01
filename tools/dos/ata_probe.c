/* Only IDENTIFY DEVICE and IDENTIFY PACKET DEVICE; no media access,
 * reset, feature change, DMA or device-control register writes. */
#include "ata_probe.h"

#define BSY 0x80u
#define DF  0x20u
#define DRQ 0x08u
#define ERR 0x01u
#define POLLS 200000UL

static int floating(uint8_t status)
{
    return status == 0xffu || status == 0u;
}

static uint8_t settled(const struct whp_ata_io *io, uint16_t control)
{
    unsigned int i;
    uint8_t s = 0;
    for (i = 0; i < 4u; ++i)
        s = io->read8(io->context, control);
    return s;
}

static uint8_t wait_status(const struct whp_ata_io *io, uint16_t control)
{
    unsigned long i;
    uint8_t status = 0;
    for (i = 0; i < POLLS; ++i) {
        status = io->read8(io->context, control);
        if (floating(status) || !(status & BSY))
            break;
    }
    return status;
}

enum whp_ata_result whp_ata_identify(const struct whp_ata_io *io,
    uint16_t command, uint16_t control, unsigned int device, uint16_t words[256])
{
    unsigned int i;
    uint8_t status, saved, selected;
    enum whp_ata_result result = WHP_ATA_UNAVAILABLE;
    int packet = 0, issued = 0;

    if (!io || !io->read8 || !io->read16 || !io->write8 || !words ||
        device > 1u || !((command == 0x1f0u && control == 0x3f6u) ||
                        (command == 0x170u && control == 0x376u)))
        return WHP_ATA_UNAVAILABLE;
    status = io->read8(io->context, control); /* Alternate status: no IRQ ack. */
    if (floating(status))
        return WHP_ATA_UNAVAILABLE;
    if (status & (BSY | DRQ))
        return WHP_ATA_BUSY;
    saved = io->read8(io->context, command + 6u);
    if (saved == 0xffu || (saved & 0xa0u) != 0xa0u)
        return WHP_ATA_UNAVAILABLE;
    selected = (uint8_t)(0xa0u | device << 4);
    io->write8(io->context, command + 6u, selected);
    (void)settled(io, control);
    status = wait_status(io, control);
    if (floating(status))
        goto restore;
    if (status & (BSY | DRQ | DF)) {
        result = WHP_ATA_BUSY;
        goto restore;
    }
    /* An ATAPI signature can remain after reset. Try packet IDENTIFY only
     * with that signature, or after an explicit ATA command abort below. */
    packet = io->read8(io->context, command + 4u) == 0x14u &&
             io->read8(io->context, command + 5u) == 0xebu;
    issued = 1;
    io->write8(io->context, command + 7u, packet ? 0xa1u : 0xecu);
    (void)settled(io, control);
    status = wait_status(io, control);
    if (!packet && !floating(status) && !(status & (BSY | DRQ | DF)) &&
        (status & ERR) && (io->read8(io->context, command + 1u) & 4u) &&
        io->read8(io->context, command + 4u) == 0x14u &&
        io->read8(io->context, command + 5u) == 0xebu) {
        packet = 1;
        io->write8(io->context, command + 7u, 0xa1u);
        (void)settled(io, control);
        status = wait_status(io, control);
    }
    if (floating(status))
        goto restore;
    if (status & BSY) {
        result = WHP_ATA_TIMEOUT;
        goto restore;
    }
    if ((status & (ERR | DF)) || !(status & DRQ)) {
        result = WHP_ATA_ERROR;
        goto restore;
    }
    /* Complete the one 512-byte PIO information block; no data writes. */
    for (i = 0; i < 256u; ++i)
        words[i] = io->read16(io->context, command);
    status = wait_status(io, control);
    if (floating(status) || (status & (BSY | DRQ | ERR | DF))) {
        result = (status & (BSY | DRQ)) ? WHP_ATA_TIMEOUT : WHP_ATA_ERROR;
        goto restore;
    }
    result = packet ? WHP_ATA_PACKET : WHP_ATA_DISK;

restore:
    /* If a command remains active, do not change selection or reset it.
     * Regular status acknowledges only the completed probe command. */
    if (!floating(status) && !(status & (BSY | DRQ))) {
        if (issued)
            (void)io->read8(io->context, command + 7u);
        io->write8(io->context, command + 6u, saved);
        (void)settled(io, control);
    } else if (floating(status) && !issued) {
        io->write8(io->context, command + 6u, saved);
        (void)settled(io, control);
    }
    return result;
}

int whp_ata_report(FILE *out, const uint16_t words[256], enum whp_ata_result expected)
{
    static const char *const versions[] = {
        "ATA-1", "ATA-2", "ATA-3", "ATA/ATAPI-4", "ATA/ATAPI-5",
        "ATA/ATAPI-6", "ATA/ATAPI-7", "ATA8-ACS", "ACS-2",
        "ACS-3", "ACS-4", "ACS-5"
    };
    unsigned int i, sum = 0, is_packet, nonzero = 0, not_ff = 0;
    uint16_t major = words[80], minor = words[81];
    for (i = 0; i < 256u; ++i) {
        nonzero |= words[i] != 0;
        not_ff |= words[i] != 0xffffu;
        sum = (sum + (words[i] & 0xffu) + (words[i] >> 8)) & 0xffu;
    }
    if (!nonzero || !not_ff || !words[0] || words[0] == 0xffffu ||
        ((words[0] & 0xc000u) == 0xc000u) ||
        ((words[255] & 0xffu) == 0xa5u && sum)) {
        fputs("Invalid or corrupt IDENTIFY block; versions unknown.\n", out);
        return 0;
    }
    /* CompactFlash's legacy 848Ah config is not a packet device. */
    is_packet = (words[0] & 0xc000u) == 0x8000u && words[0] != 0x848au;
    if ((expected == WHP_ATA_PACKET && !is_packet) ||
        (expected == WHP_ATA_DISK && is_packet)) {
        fputs("IDENTIFY command/type disagreement; versions unknown.\n", out);
        return 0;
    }
    fprintf(out, "%s IDENTIFY word 0=%04Xh", is_packet ? "ATAPI" : "ATA", words[0]);
    if (is_packet)
        fprintf(out, " peripheral type=%02Xh", (words[0] >> 8) & 31u);
    fputc('\n', out);
    fprintf(out, "Major revision bitmap (word 80): %04Xh\n", major);
    if (!major || major == 0xffffu) {
        fputs("  Major revisions not reported.\n", out);
    } else {
        for (i = 0; i < sizeof(versions)/sizeof(versions[0]); ++i)
            if (major & (1u << (i + 1u)))
                fprintf(out, "  Advertised: %s\n", versions[i]);
        if (major & 0xe001u)
            fputs("  Other/reserved bits retained; not interpreted.\n", out);
    }
    if (!minor || minor == 0xffffu)
        fputs("Minor revision not reported.\n", out);
    else
        fprintf(out, "Minor revision code (word 81): %04Xh\n", minor);
    if (words[222] && words[222] != 0xffffu) {
        unsigned int transport = words[222] >> 12;
        fprintf(out, "Transport word 222=%04Xh (%s).\n", words[222],
                transport == 0u ? "parallel ATA" : transport == 1u ?
                "serial ATA" : "uninterpreted transport");
    } else {
        fputs("Transport revision not reported.\n", out);
    }
    fputs("Drive-reported claims, not negotiated speed or controller capability.\n", out);
    return 1;
}

int whp_ata_file(FILE *in, FILE *out)
{
    uint16_t words[256];
    unsigned int i;
    int lo, hi;
    for (i = 0; i < 256u; ++i) {
        lo = fgetc(in);
        hi = fgetc(in);
        if (lo == EOF || hi == EOF)
            goto bad;
        words[i] = (uint16_t)((unsigned int)lo | (unsigned int)hi << 8);
    }
    if (fgetc(in) != EOF || ferror(in))
        goto bad;
    return whp_ata_report(out, words, WHP_ATA_UNAVAILABLE) ? 0 : 1;
bad:
    fputs("Expected exactly one 512-byte binary IDENTIFY block.\n", out);
    return 1;
}
