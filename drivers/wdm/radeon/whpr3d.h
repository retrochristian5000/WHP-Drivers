/* What WHPR3D.SYS and R3DREAD.EXE say to each other. */
#ifndef WHP_WHPR3D_H
#define WHP_WHPR3D_H

#include "r3d_survey.h"

/* CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_READ_ACCESS) */
#define WHPR3D_CONTROL_SURVEY 0x00226000uL
#define WHPR3D_VERSION 1uL

enum whpr3d_result {
    WHPR3D_OK = 0,
    WHPR3D_BAD_ADDRESS,   /* its register address makes no sense */
    WHPR3D_MEMORY_OFF,    /* Windows or the BIOS switched its memory off */
    WHPR3D_NOT_ALONE,     /* more than one match: do not guess */
    WHPR3D_NOT_FOUND,
    WHPR3D_NOT_MAPPED,    /* Windows refused to map the registers */
    WHPR3D_SILENT         /* mapped, but every bit reads as one */
};

struct whpr3d_report {
    uint32_t version, result;
    uint32_t devfn;                     /* on bus 0: device * 8 + function */
    uint32_t pci[16];                   /* its first 64 configuration bytes */
    uint32_t values[R3D_SURVEY_ROWS];   /* same order as r3d_survey[] */
};

/* Driver side. Reads one aligned word of bus 0 configuration space. Each
 * Windows family has its own file: pci_9x.c or pci_nt.c. */
uint32_t whpr3d_pci_read(uint32_t devfn, uint32_t offset);

/* Program side. Calls "line" once for each line of text. */
void whpr3d_print(const struct whpr3d_report *report,
                  void (*line)(void *context, const char *text), void *context);

#endif
