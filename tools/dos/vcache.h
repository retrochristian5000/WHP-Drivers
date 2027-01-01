#ifndef WHP_DOS_VCACHE_H
#define WHP_DOS_VCACHE_H
#include <stdint.h>
#include <stdio.h>

enum whp_windows_profile {
    WHP_WIN_UNKNOWN, WHP_WIN_WFW311, WHP_WIN_95, WHP_WIN_98,
    WHP_WIN_98SE, WHP_WIN_ME
};
int whp_vcache_profile(const char *name, enum whp_windows_profile *profile);
int whp_vcache_ram(const char *text, uint32_t *mib);
int whp_vcache_report(FILE *input, FILE *out, enum whp_windows_profile profile,
                      uint32_t ram_mib);
#endif
