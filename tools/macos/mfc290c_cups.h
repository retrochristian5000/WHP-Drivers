/* Read-only CUPS queue model audit for the macOS Brother probe. */
#ifndef WHP_MFC290C_MACOS_CUPS_H
#define WHP_MFC290C_MACOS_CUPS_H

#include <cups/ipp.h>

struct whp_fax_queue_counts {
    unsigned int destinations, model_candidates, missing_model_labels;
    unsigned int accepting, blocked, nonlocal, not_fax, unknown;
};

/* Parse a local scheduler response or offline fixture, never send a job. */
int whp_mfc290c_analyze_ipp(ipp_t *response, struct whp_fax_queue_counts *counts);

/* Queries only a local CUPS scheduler, with bounded I/O. Does not print,
 * dial, add, or modify queues. Returns 0 for an inventory (even empty),
 * 1 for unavailable/nonlocal. Model-label matches are not USB bindings.
 */
int whp_mfc290c_report_cups(void);

#endif
