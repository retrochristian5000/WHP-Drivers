#ifndef WHP_DOS_HDA_REPORT_H
#define WHP_DOS_HDA_REPORT_H
#include <stdio.h>
#include "../../drivers/audio/hda/hda_probe.h"

/* Presentation of captured data only. No physical address mapping. */
int whp_hda_pci_report(FILE *out, const uint8_t *cfg, size_t len);
int whp_hda_regs_file(FILE *input, FILE *out);
#endif
