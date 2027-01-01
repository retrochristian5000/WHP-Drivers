/* WHPPROBE internal XMS transport. Keep the far address as offset:segment
 * words in memory. The DOS build uses 16-bit small-model near pointers. */
#ifndef WHP_DOS_XMS_H
#define WHP_DOS_XMS_H
#include <stdint.h>
#include <stdio.h>

struct whp_xms {
    uint16_t offset, segment;
    uint32_t ax, dx, cx;
    uint16_t bx;
};

int whp_xms_find(struct whp_xms *r);
void whp_xms_call(struct whp_xms *r, unsigned int request);
void whp_xms_report(FILE *stream);
#endif
