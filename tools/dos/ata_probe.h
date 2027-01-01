#ifndef WHP_DOS_ATA_PROBE_H
#define WHP_DOS_ATA_PROBE_H
#include <stdint.h>
#include <stdio.h>

struct whp_ata_io {
    void *context;
    uint8_t (*read8)(void *, uint16_t);
    uint16_t (*read16)(void *, uint16_t);
    void (*write8)(void *, uint16_t, uint8_t);
};
enum whp_ata_result {
    WHP_ATA_UNAVAILABLE, WHP_ATA_BUSY, WHP_ATA_ERROR,
    WHP_ATA_TIMEOUT, WHP_ATA_DISK, WHP_ATA_PACKET
};
enum whp_ata_result whp_ata_identify(const struct whp_ata_io *io,
    uint16_t command, uint16_t control, unsigned int device, uint16_t words[256]);
int whp_ata_report(FILE *out, const uint16_t words[256], enum whp_ata_result expected);
int whp_ata_file(FILE *in, FILE *out);
int whp_ata_dos_real_mode(void);
void whp_ata_dos_io(struct whp_ata_io *io);
#endif
