#ifndef WHP_DOS_MEMMGR_H
#define WHP_DOS_MEMMGR_H
#include <stdint.h>
#include <stdio.h>

/* Device name evidence is not authentication or a capability guarantee. */
enum whp_memmgr_device {
    WHP_MM_UNAVAILABLE, WHP_MM_CHARACTER, WHP_MM_FILE,
    WHP_MM_QUERY_ERROR, WHP_MM_CLOSE_ERROR
};
enum whp_memmgr_qpi {
    WHP_QPI_SKIPPED, WHP_QPI_NO_REPLY, WHP_QPI_BAD_POINTER, WHP_QPI_COMPATIBLE
};
struct whp_memmgr_qpi_reply {
    uint16_t state, ah, segment, offset;
};
/* These read-only queries never issue vendor IOCTL data requests, invoke
 * returned entry points, allocate manager pages or change memory mapping. */
unsigned int whp_memmgr_device_query(const char *name);
void whp_memmgr_qpi_query(struct whp_memmgr_qpi_reply *reply,
                          unsigned int ems_ready);
void whp_memmgr_report(FILE *stream, unsigned int ems_ready);
#endif
