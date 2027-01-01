#ifndef WHP_DOS_CONFIG_SYS_H
#define WHP_DOS_CONFIG_SYS_H

#include <stdio.h>
#include "dos_version.h"

enum whp_config_key {
    WHP_CONFIG_STACKS, WHP_CONFIG_BUFFERS, WHP_CONFIG_LASTDRIVE, WHP_CONFIG_HIMEM
};

const char *whp_config_name(enum whp_config_key key);

struct whp_config_entry {
    /* LASTDRIVE stores the inclusive letter count (A=1 through Z=26). */
    unsigned int count, second, has_second, high;
    unsigned int found, ambiguous, malformed;
};

/* Read one directive family per invocation. Keep optional values distinct
 * from explicit zero, even for DOS profiles where we cannot give advice. */
int whp_config_read(FILE *input, FILE *output, enum whp_config_key key,
                    struct whp_config_entry *entry);
int whp_config_can_advise(const struct whp_config_entry *entry, FILE *output,
                          enum whp_dos_api_profile profile);

#endif
