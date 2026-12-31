#include "mfc290c_fax_transport.h"
#include <stddef.h>

static int complete_ops(const struct whp_fax_transport_ops *ops)
{
    return ops && ops->start && ops->poll && ops->cancel;
}

int whp_fax_transport_init(struct whp_fax_transport *s,
    uint64_t job_id, const struct whp_mfc290c_pc_fax_document *document,
    const struct whp_fax_transport_ops *ops, void *context)
{
    struct whp_fax_transport fresh = {
        {WHP_FAX_JOB_PREPARED, 0, 0, 0}, job_id, ops, context
    };

    if (!s || !job_id || (ops && !complete_ops(ops)) ||
        whp_mfc290c_pc_fax_check(document) !=
            WHP_MFC290C_PC_FAX_DOCUMENT_ACCEPTABLE)
        return 0;
    *s = fresh;
    return 1;
}

int whp_fax_transport_available(const struct whp_fax_transport *s)
{
    return s && s->job_id && complete_ops(s->ops);
}

static enum whp_fax_transport_result lost(struct whp_fax_transport *s)
{
    (void)whp_fax_job_step(&s->job, WHP_FAX_EVENT_TRANSPORT_LOST);
    return WHP_FAX_TRANSPORT_LOST;
}

enum whp_fax_transport_result whp_fax_transport_submit(
    struct whp_fax_transport *s)
{
    if (!s || !s->job_id || s->job.state != WHP_FAX_JOB_RENDERED)
        return WHP_FAX_TRANSPORT_INVALID;
    if (!whp_fax_transport_available(s))
        return WHP_FAX_TRANSPORT_UNAVAILABLE;
    /* Commit the submission boundary before a possible side effect. */
    if (!whp_fax_job_step(&s->job, WHP_FAX_EVENT_BACKEND_SUBMITTED))
        return WHP_FAX_TRANSPORT_INVALID;
    if (s->ops->start(s->context, s->job_id) != 1)
        return lost(s);
    return WHP_FAX_TRANSPORT_OK;
}

static int active(const struct whp_fax_job *job)
{
    switch (job->state) {
    case WHP_FAX_JOB_SUBMITTED:
    case WHP_FAX_JOB_DEVICE_ACCEPTED:
    case WHP_FAX_JOB_DIALING:
    case WHP_FAX_JOB_NEGOTIATING:
    case WHP_FAX_JOB_CANCEL_PENDING:
        return 1;
    default:
        return 0;
    }
}

enum whp_fax_transport_result whp_fax_transport_poll(
    struct whp_fax_transport *s)
{
    struct whp_fax_transport_event e = {0, 0};
    int result;
    if (!whp_fax_transport_available(s) || !active(&s->job))
        return WHP_FAX_TRANSPORT_INVALID;
    result = s->ops->poll(s->context, &e);
    if (result == 0)
        return WHP_FAX_TRANSPORT_WAITING;
    if (result != 1)
        return lost(s);
    if (e.job_id != s->job_id)
        return WHP_FAX_TRANSPORT_STALE;

    /* Spooler events and client-side lifecycle events are not device
     * status. Reject them even if their IDs happen to coincide.
     */
    switch (e.event) {
    case WHP_FAX_EVENT_DEVICE_ACCEPTED:
    case WHP_FAX_EVENT_DEVICE_DIALING:
    case WHP_FAX_EVENT_DEVICE_NEGOTIATING:
    case WHP_FAX_EVENT_DEVICE_DELIVERED:
    case WHP_FAX_EVENT_DEVICE_FAILED:
    case WHP_FAX_EVENT_DEVICE_CANCELLED:
        return whp_fax_job_step(&s->job, e.event) ?
            WHP_FAX_TRANSPORT_OK : WHP_FAX_TRANSPORT_INVALID;
    case WHP_FAX_EVENT_TRANSPORT_LOST:
        return lost(s);
    default:
        return WHP_FAX_TRANSPORT_INVALID;
    }
}

enum whp_fax_transport_result whp_fax_transport_cancel(
    struct whp_fax_transport *s)
{
    if (!s || !s->job_id)
        return WHP_FAX_TRANSPORT_INVALID;
    if (!whp_fax_job_step(&s->job, WHP_FAX_EVENT_CANCEL_REQUEST))
        return WHP_FAX_TRANSPORT_INVALID;
    if (s->job.state == WHP_FAX_JOB_CANCELLED)
        return WHP_FAX_TRANSPORT_OK;
    if (!whp_fax_transport_available(s) ||
        s->ops->cancel(s->context, s->job_id) != 1)
        return lost(s);
    return WHP_FAX_TRANSPORT_OK;
}
