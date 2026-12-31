/* Local CUPS queue metadata, separate from USB registry and modem evidence. */
#include <cups/cups.h>
#include <cups/http.h>
#include <sys/socket.h>
#include <stdio.h>
#include <string.h>

#include "mfc290c_cups.h"
#include "mfc290c_fax_queue.h"
#include "mfc290c_model_match.h"

_Static_assert(WHP_CUPS_QUEUE_FAX == CUPS_PRINTER_FAX, "CUPS fax bit differs");
_Static_assert(WHP_CUPS_QUEUE_CLASS == CUPS_PRINTER_CLASS, "CUPS class bit differs");
_Static_assert(WHP_CUPS_QUEUE_REMOTE == CUPS_PRINTER_REMOTE, "CUPS remote bit differs");
_Static_assert(WHP_CUPS_QUEUE_IMPLICIT == CUPS_PRINTER_IMPLICIT, "CUPS implicit bit differs");
_Static_assert(WHP_CUPS_QUEUE_REJECTING == CUPS_PRINTER_REJECTING, "CUPS rejecting bit differs");
_Static_assert(WHP_CUPS_QUEUE_DELETE == CUPS_PRINTER_DELETE, "CUPS delete bit differs");
_Static_assert(WHP_CUPS_QUEUE_DISCOVERED == CUPS_PRINTER_DISCOVERED, "CUPS discovered bit differs");

static int local_scheduler(const char *server)
{
    /* cupsServer() may be a user-selected remote server. Never send an
     * inventory request there implicitly, or print its name in logs. */
    return server && (server[0] == '/' || strcmp(server, "localhost") == 0 ||
                      strcmp(server, "127.0.0.1") == 0 ||
                      strcmp(server, "::1") == 0);
}

static int timed_out(http_t *http, void *data)
{
    (void)http;
    (void)data;
    return 0;
}

static const char *no_password(const char *prompt, http_t *http,
                               const char *method, const char *resource,
                               void *data)
{
    (void)prompt;
    (void)http;
    (void)method;
    (void)resource;
    (void)data;
    return NULL; /* Never invite an interactive credential prompt. */
}

struct queue_attributes {
    const char *model;
    char type[16], state[16];
    const char *accepting;
    unsigned int seen;
    unsigned int invalid;
};

enum {
    MODEL_SEEN = 1u, TYPE_SEEN = 2u, STATE_SEEN = 4u, ACCEPT_SEEN = 8u
};

static void read_attribute(struct queue_attributes *q, ipp_attribute_t *attr)
{
    const char *name = ippGetName(attr);
    ipp_tag_t tag = ippGetValueTag(attr);
    unsigned int bit = 0u;
    if (strcmp(name, "printer-make-and-model") == 0) bit = MODEL_SEEN;
    else if (strcmp(name, "printer-type") == 0) bit = TYPE_SEEN;
    else if (strcmp(name, "printer-state") == 0) bit = STATE_SEEN;
    else if (strcmp(name, "printer-is-accepting-jobs") == 0) bit = ACCEPT_SEEN;
    if (!bit) return;
    if ((q->seen & bit) || ippGetCount(attr) != 1) {
        q->invalid |= bit;
        return;
    }
    q->seen |= bit;
    if (bit == MODEL_SEEN && (tag == IPP_TAG_TEXT || tag == IPP_TAG_TEXTLANG))
        q->model = ippGetString(attr, 0, NULL);
    else if (bit == TYPE_SEEN && tag == IPP_TAG_ENUM)
        snprintf(q->type, sizeof(q->type), "%d", ippGetInteger(attr, 0));
    else if (bit == STATE_SEEN && tag == IPP_TAG_ENUM)
        snprintf(q->state, sizeof(q->state), "%d", ippGetInteger(attr, 0));
    else if (bit == ACCEPT_SEEN && tag == IPP_TAG_BOOLEAN)
        q->accepting = ippGetBoolean(attr, 0) ? "true" : "false";
    else
        q->invalid |= bit;
}

static void count_queue(const struct queue_attributes *q, struct whp_fax_queue_counts *counts)
{
    enum whp_mfc290c_fax_queue_state state;
    ++counts->destinations;
    if (!q->model || (q->invalid & MODEL_SEEN)) {
        ++counts->missing_model_labels;
        return;
    }
    state = whp_mfc290c_fax_queue_classify(q->model,
        (q->invalid & TYPE_SEEN) ? NULL : q->type,
        (q->invalid & STATE_SEEN) ? NULL : q->state,
        (q->invalid & ACCEPT_SEEN) ? NULL : q->accepting);
    if (state == WHP_FAX_QUEUE_NOT_MODEL)
        return;
    ++counts->model_candidates;
    switch (state) {
    case WHP_FAX_QUEUE_METADATA_UNKNOWN: ++counts->unknown; break;
    case WHP_FAX_QUEUE_NOT_FAX: ++counts->not_fax; break;
    case WHP_FAX_QUEUE_REMOTE_OR_CLASS: ++counts->nonlocal; break;
    case WHP_FAX_QUEUE_BLOCKED: ++counts->blocked; break;
    case WHP_FAX_QUEUE_ACCEPTING_UNVERIFIED: ++counts->accepting; break;
    default: break;
    }
}

int whp_mfc290c_analyze_ipp(ipp_t *response, struct whp_fax_queue_counts *counts)
{
    ipp_attribute_t *attr;
    struct queue_attributes q = {0};
    int have_group = 0;
    if (!response || !counts || ippGetStatusCode(response) >= IPP_STATUS_ERROR_BAD_REQUEST)
        return 1;
    memset(counts, 0, sizeof(*counts));
    for (attr = ippFirstAttribute(response); attr; attr = ippNextAttribute(response)) {
        if (ippGetGroupTag(attr) != IPP_TAG_PRINTER || !ippGetName(attr)) {
            if (have_group) {
                count_queue(&q, counts);
                memset(&q, 0, sizeof(q));
                have_group = 0;
            }
            continue;
        }
        have_group = 1;
        read_attribute(&q, attr);
    }
    if (have_group)
        count_queue(&q, counts);
    return 0;
}

int whp_mfc290c_report_cups(void)
{
    const char *server = cupsServer();
    http_t *http;
    ipp_t *request, *response;
    struct whp_fax_queue_counts counts;
    int failed;
    static const char * const requested[] = {
        "printer-make-and-model", "printer-type", "printer-state",
        "printer-is-accepting-jobs"
    };

    if (!local_scheduler(server)) {
        puts("CUPS fax-audit status=nonlocal-server-skipped; no remote query or job.");
        return 1;
    }

    /* cupsGetDests2 also performs DNS-SD discovery for a local scheduler.
     * Use the local scheduler's read-only IPP request directly, limiting
     * requested attributes and avoiding saved instances or network scan. */
    http = httpConnect2(server, ippPort(), NULL, AF_UNSPEC,
                        cupsEncryption(), 1, 3000, NULL);
    if (!http) {
        puts("CUPS fax-audit status=unavailable; local scheduler connection failed.");
        return 1;
    }
    httpSetTimeout(http, 5.0, timed_out, NULL);
    request = ippNewRequest(IPP_OP_CUPS_GET_PRINTERS);
    if (!request) {
        httpClose(http);
        puts("CUPS fax-audit status=unavailable; request allocation failed.");
        return 1;
    }
    if (!cupsUser() ||
        !ippAddString(request, IPP_TAG_OPERATION, IPP_TAG_NAME,
                      "requesting-user-name", NULL, cupsUser()) ||
        !ippAddStrings(request, IPP_TAG_OPERATION, IPP_TAG_KEYWORD,
                       "requested-attributes", 4, NULL, requested)) {
        ippDelete(request);
        httpClose(http);
        puts("CUPS fax-audit status=unavailable; cannot construct limited request.");
        return 1;
    }
    cupsSetPasswordCB2(no_password, NULL);
    response = cupsDoRequest(http, request, "/");
    cupsSetPasswordCB2(NULL, NULL);
    failed = whp_mfc290c_analyze_ipp(response, &counts);
    if (response) ippDelete(response);
    httpClose(http);
    if (failed) {
        puts("CUPS fax-audit status=unavailable; local destination inventory failed.");
        return 1;
    }

    printf("CUPS destinations=%u MFC-290C model-label candidates=%u"
           " missing-model-label=%u\n",
           counts.destinations, counts.model_candidates, counts.missing_model_labels);
    printf("CUPS fax-audit status=metadata-only accepting-unverified=%u"
           " blocked=%u remote-or-class=%u not-fax=%u unknown=%u\n",
           counts.accepting, counts.blocked, counts.nonlocal, counts.not_fax, counts.unknown);
    puts("CUPS model-label fax candidates are not USB bindings or verified PC-FAX transport.");
    puts("No jobs submitted, queues changed, numbers dialed or fax delivery asserted.");
    return 0;
}
