/* Portable interpretation of CUPS queue metadata. This is not PrinterCaps,
 * USB evidence, a printer connection, or authorization to submit a fax. */
#ifndef WHP_MFC290C_FAX_QUEUE_H
#define WHP_MFC290C_FAX_QUEUE_H

#include <stdint.h>

#define WHP_CUPS_QUEUE_CLASS       UINT32_C(0x00000001)
#define WHP_CUPS_QUEUE_REMOTE      UINT32_C(0x00000002)
#define WHP_CUPS_QUEUE_IMPLICIT    UINT32_C(0x00010000)
#define WHP_CUPS_QUEUE_FAX         UINT32_C(0x00040000)
#define WHP_CUPS_QUEUE_REJECTING   UINT32_C(0x00080000)
#define WHP_CUPS_QUEUE_DELETE      UINT32_C(0x00100000)
#define WHP_CUPS_QUEUE_DISCOVERED  UINT32_C(0x01000000)

enum whp_mfc290c_fax_queue_state {
    WHP_FAX_QUEUE_NOT_MODEL = 0,
    WHP_FAX_QUEUE_METADATA_UNKNOWN,
    WHP_FAX_QUEUE_NOT_FAX,
    WHP_FAX_QUEUE_REMOTE_OR_CLASS,
    WHP_FAX_QUEUE_BLOCKED,
    WHP_FAX_QUEUE_ACCEPTING_UNVERIFIED
};

/* Inputs are CUPS destination option strings, never vendor PPD PrinterCaps.
 * All accepting classifications remain unauthenticated/transport-unverified.
 */
enum whp_mfc290c_fax_queue_state whp_mfc290c_fax_queue_classify(
    const char *model, const char *printer_type, const char *printer_state,
    const char *accepting_jobs);

#endif
