#ifndef WHP_DOS_STACKS_H
#define WHP_DOS_STACKS_H

#include <stdio.h>
#include "dos_version.h"

/* The caller supplies a read-only binary input and a refined DOS profile.
 * Return 1 on incomplete input, 0 after a complete advisory report. */
int whp_stacks_report(FILE *input, FILE *output, enum whp_dos_api_profile profile);

#endif
