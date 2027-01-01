#ifndef WHP_DOS_BUFFERS_H
#define WHP_DOS_BUFFERS_H

#include <stdio.h>
#include "dos_version.h"

/* Read a binary CONFIG.SYS stream. Return 1 if the scan was incomplete. */
int whp_buffers_report(FILE *input, FILE *output, enum whp_dos_api_profile profile);

#endif
