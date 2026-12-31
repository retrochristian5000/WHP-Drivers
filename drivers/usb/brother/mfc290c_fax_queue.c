#include "mfc290c_fax_queue.h"
#include "mfc290c_model_match.h"
#include <stddef.h>
#include <string.h>

/* CUPS printer-type is a decimal bitmask (not hexadecimal or a negative
 * signed integer). Unlike atoi(), reject malformed or overflowing values.
 */
static int parse_type(const char *str, uint32_t *out)
{
    uint32_t value = 0;
    unsigned int n = 0;
    if (!str || !*str)
        return 0;
    while (*str) {
        unsigned int digit;
        if (++n > 10u || *str < '0' || *str > '9')
            return 0;
        digit = (unsigned int)(*str++ - '0');
        if (value > (UINT32_MAX - digit) / 10u)
            return 0;
        value = value * 10u + digit;
    }
    *out = value;
    return 1;
}

enum whp_mfc290c_fax_queue_state whp_mfc290c_fax_queue_classify(
    const char *model, const char *printer_type, const char *printer_state,
    const char *accepting_jobs)
{
    uint32_t flags;
    int accepting;
    if (!whp_mfc290c_cups_model_candidate(model))
        return WHP_FAX_QUEUE_NOT_MODEL;
    if (!parse_type(printer_type, &flags))
        return WHP_FAX_QUEUE_METADATA_UNKNOWN;
    if (!(flags & WHP_CUPS_QUEUE_FAX))
        return WHP_FAX_QUEUE_NOT_FAX;
    if (flags & (WHP_CUPS_QUEUE_REMOTE | WHP_CUPS_QUEUE_CLASS |
                 WHP_CUPS_QUEUE_IMPLICIT | WHP_CUPS_QUEUE_DISCOVERED))
        return WHP_FAX_QUEUE_REMOTE_OR_CLASS;
    if (flags & (WHP_CUPS_QUEUE_REJECTING | WHP_CUPS_QUEUE_DELETE))
        return WHP_FAX_QUEUE_BLOCKED;
    if (!accepting_jobs || !printer_state)
        return WHP_FAX_QUEUE_METADATA_UNKNOWN;
    if (strcmp(accepting_jobs, "true") == 0)
        accepting = 1;
    else if (strcmp(accepting_jobs, "false") == 0)
        accepting = 0;
    else
        return WHP_FAX_QUEUE_METADATA_UNKNOWN;

    /* IPP printer-state: 3 idle, 4 processing, 5 stopped. Accepting jobs
     * is a separate boolean. Processing does not mean queue unavailable.
     */
    if (!accepting || strcmp(printer_state, "5") == 0)
        return WHP_FAX_QUEUE_BLOCKED;
    if (strcmp(printer_state, "3") != 0 && strcmp(printer_state, "4") != 0)
        return WHP_FAX_QUEUE_METADATA_UNKNOWN;
    return WHP_FAX_QUEUE_ACCEPTING_UNVERIFIED;
}
