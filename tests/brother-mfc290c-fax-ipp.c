/* Native libcups typed IPP response fixture, no daemon or network required. */
#include "../tools/macos/mfc290c_cups.h"
#include <cups/cups.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void add_queue(ipp_t *response, const char *model, int type,
                      int state, int accepting)
{
    if (model)
        assert(ippAddString(response, IPP_TAG_PRINTER, IPP_TAG_TEXT,
                            "printer-make-and-model", NULL, model));
    assert(ippAddInteger(response, IPP_TAG_PRINTER, IPP_TAG_ENUM,
                         "printer-type", type));
    assert(ippAddInteger(response, IPP_TAG_PRINTER, IPP_TAG_ENUM,
                         "printer-state", state));
    assert(ippAddBoolean(response, IPP_TAG_PRINTER,
                         "printer-is-accepting-jobs", (char)accepting));
}

int main(void)
{
    ipp_t *response = ippNew();
    struct whp_fax_queue_counts counts;
    const char *model = "Brother MFC-290C CUPS";
    assert(response);
    ippSetStatusCode(response, IPP_STATUS_OK);
    add_queue(response, model, CUPS_PRINTER_FAX, 3, 1);
    assert(ippAddSeparator(response));
    add_queue(response, model, CUPS_PRINTER_FAX, 5, 1);
    assert(ippAddSeparator(response));
    add_queue(response, model, CUPS_PRINTER_FAX | CUPS_PRINTER_REMOTE, 3, 1);
    assert(ippAddSeparator(response));
    add_queue(response, model, 33292, 3, 1);
    assert(ippAddSeparator(response));
    add_queue(response, model, CUPS_PRINTER_FAX, 3, 1);
    /* Contradictory repeated type is malformed; cannot imply a usable queue. */
    assert(ippAddInteger(response, IPP_TAG_PRINTER, IPP_TAG_ENUM,
                         "printer-type", 0));
    assert(ippAddSeparator(response));
    add_queue(response, NULL, CUPS_PRINTER_FAX, 3, 1);
    assert(whp_mfc290c_analyze_ipp(response, &counts) == 0);
    assert(counts.destinations == 6u && counts.model_candidates == 5u);
    assert(counts.accepting == 1u && counts.blocked == 1u);
    assert(counts.nonlocal == 1u && counts.not_fax == 1u &&
           counts.unknown == 1u && counts.missing_model_labels == 1u);
    ippSetStatusCode(response, IPP_STATUS_ERROR_INTERNAL);
    assert(whp_mfc290c_analyze_ipp(response, &counts) == 1);
    assert(counts.destinations == 6u);
    ippDelete(response);
    puts("Native libcups IPP typed queue grouping, malformed response and fax preflight passed");
    return 0;
}
