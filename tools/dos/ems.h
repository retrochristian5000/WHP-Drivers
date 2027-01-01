#ifndef WHP_DOS_EMS_H
#define WHP_DOS_EMS_H
#include <stdio.h>

/* No EMS or XMS runtime prerequisite. No allocation or page mapping. */
void whp_ems_report(FILE *stream);
#endif
