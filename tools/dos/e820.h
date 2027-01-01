#ifndef WHP_DOS_E820_H
#define WHP_DOS_E820_H
#include <stdint.h>
#include <stdio.h>

/* The BIOS writes a byte descriptor into our low-memory buffer, never
 * into any of the physical ranges described by the descriptor. */
struct whp_e820_reply {
    uint32_t continuation, signature, size;
    uint16_t flags;
    uint8_t bytes[24];
};
#define WHP_E820_MAX 128u
enum whp_e820_status {
    WHP_E820_UNAVAILABLE, WHP_E820_INCOMPLETE, WHP_E820_COMPLETE
};
struct whp_e820_summary {
    uint64_t usable, above4g, highest_end;
    unsigned int ranges;
};
enum whp_e820_status whp_e820_collect(int (*query)(struct whp_e820_reply *),
                                     struct whp_e820_summary *summary);
int whp_e820_query(struct whp_e820_reply *reply);
void whp_e820_report(FILE *stream);
#endif
