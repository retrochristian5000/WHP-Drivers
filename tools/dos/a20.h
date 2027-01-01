#ifndef WHP_DOS_A20_H
#define WHP_DOS_A20_H

#include <stdio.h>

/* Two independent, optional BIOS queries. No A20 state changes. */
void whp_a20_report(FILE *stream);

#endif
