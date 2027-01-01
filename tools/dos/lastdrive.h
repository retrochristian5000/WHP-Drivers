#ifndef WHP_DOS_LASTDRIVE_H
#define WHP_DOS_LASTDRIVE_H

#include <stdio.h>
#include "dos_version.h"

/* Read a binary CONFIG.SYS stream. Return 1 if the scan was incomplete. */
int whp_lastdrive_report(FILE *input, FILE *output, enum whp_dos_api_profile profile);

#endif
