#include "mfc290c_fax_transport.h"
#include <assert.h>
#include <stdio.h>

struct fixture {
    struct whp_fax_transport *session;
    struct whp_fax_transport_event next;
    int start_result, poll_result, cancel_result;
    unsigned starts, polls, cancels;
};

static int start(void *p, uint64_t id)
{
    struct fixture *f = p;
    assert(id == f->session->job_id);
    assert(f->session->job.state == WHP_FAX_JOB_SUBMITTED);
    ++f->starts;
    return f->start_result;
}

static int poll(void *p, struct whp_fax_transport_event *e)
{
    struct fixture *f = p;
    ++f->polls;
    *e = f->next;
    return f->poll_result;
}

static int cancel(void *p, uint64_t id)
{
    struct fixture *f = p;
    assert(id == f->session->job_id);
    assert(f->session->job.state == WHP_FAX_JOB_CANCEL_PENDING);
    ++f->cancels;
    return f->cancel_result;
}

static const struct whp_fax_transport_ops ops = {start, poll, cancel};

static const struct whp_mfc290c_pc_fax_document mono = {
    2, WHP_MFC290C_PC_FAX_MONO
};

static void prepare(struct whp_fax_transport *s)
{
    assert(whp_fax_job_step(&s->job, WHP_FAX_EVENT_QUEUE));
    assert(whp_fax_job_step(&s->job, WHP_FAX_EVENT_RENDERED));
}

static void reset(struct fixture *f, struct whp_fax_transport *s)
{
    struct fixture fresh = {s, {0, 0}, 1, 1, 1, 0, 0, 0};
    *f = fresh;
    assert(whp_fax_transport_init(s, 42, &mono, &ops, f));
    prepare(s);
}

static enum whp_fax_transport_result event(
    struct fixture *f, uint64_t id, enum whp_fax_job_event e)
{
    f->next.job_id = id;
    f->next.event = e;
    return whp_fax_transport_poll(f->session);
}

int main(void)
{
    struct whp_fax_transport s;
    struct fixture f;
    struct whp_mfc290c_pc_fax_document color = {
        1, WHP_MFC290C_PC_FAX_COLOR
    };
    struct whp_fax_transport_ops incomplete = {start, NULL, cancel};

    assert(!whp_fax_transport_init(&s, 0, &mono, NULL, NULL));
    assert(!whp_fax_transport_init(&s, 42, &color, NULL, NULL));
    assert(!whp_fax_transport_init(&s, 42, &mono, &incomplete, NULL));
    assert(whp_fax_transport_init(&s, 42, &mono, NULL, NULL));
    assert(!whp_fax_transport_available(&s));
    prepare(&s);
    assert(whp_fax_transport_submit(&s) == WHP_FAX_TRANSPORT_UNAVAILABLE);
    assert(s.job.state == WHP_FAX_JOB_RENDERED && !s.job.submission_started);
    assert(whp_fax_transport_cancel(&s) == WHP_FAX_TRANSPORT_OK);
    assert(s.job.state == WHP_FAX_JOB_CANCELLED);

    reset(&f, &s);
    assert(whp_fax_transport_available(&s));
    assert(whp_fax_transport_submit(&s) == WHP_FAX_TRANSPORT_OK);
    assert(whp_fax_transport_submit(&s) == WHP_FAX_TRANSPORT_INVALID);
    assert(f.starts == 1);
    f.poll_result = 0;
    assert(whp_fax_transport_poll(&s) == WHP_FAX_TRANSPORT_WAITING);
    f.poll_result = 1;
    assert(event(&f, 41, WHP_FAX_EVENT_DEVICE_ACCEPTED) ==
           WHP_FAX_TRANSPORT_STALE);
    assert(event(&f, 42, WHP_FAX_EVENT_CUPS_COMPLETED) ==
           WHP_FAX_TRANSPORT_INVALID);
    assert(event(&f, 42, WHP_FAX_EVENT_DEVICE_DELIVERED) ==
           WHP_FAX_TRANSPORT_INVALID);
    assert(event(&f, 42, WHP_FAX_EVENT_DEVICE_ACCEPTED) ==
           WHP_FAX_TRANSPORT_OK);
    assert(event(&f, 42, WHP_FAX_EVENT_DEVICE_ACCEPTED) ==
           WHP_FAX_TRANSPORT_INVALID);
    assert(event(&f, 42, WHP_FAX_EVENT_DEVICE_DIALING) ==
           WHP_FAX_TRANSPORT_OK);
    assert(event(&f, 42, WHP_FAX_EVENT_DEVICE_NEGOTIATING) ==
           WHP_FAX_TRANSPORT_OK);
    assert(whp_fax_transport_cancel(&s) == WHP_FAX_TRANSPORT_OK);
    assert(whp_fax_transport_cancel(&s) == WHP_FAX_TRANSPORT_INVALID);
    assert(f.cancels == 1);
    assert(event(&f, 42, WHP_FAX_EVENT_DEVICE_DELIVERED) ==
           WHP_FAX_TRANSPORT_OK);
    assert(s.job.state == WHP_FAX_JOB_DELIVERED);
    assert(whp_fax_transport_poll(&s) == WHP_FAX_TRANSPORT_INVALID);

    reset(&f, &s);
    assert(whp_fax_transport_cancel(&s) == WHP_FAX_TRANSPORT_OK);
    assert(!f.starts && !f.cancels && s.job.state == WHP_FAX_JOB_CANCELLED);
    reset(&f, &s);
    f.start_result = -1;
    assert(whp_fax_transport_submit(&s) == WHP_FAX_TRANSPORT_LOST);
    assert(s.job.state == WHP_FAX_JOB_UNKNOWN);
    assert(whp_fax_transport_submit(&s) == WHP_FAX_TRANSPORT_INVALID);
    assert(f.starts == 1);
    reset(&f, &s);
    assert(whp_fax_transport_submit(&s) == WHP_FAX_TRANSPORT_OK);
    f.poll_result = -1;
    assert(whp_fax_transport_poll(&s) == WHP_FAX_TRANSPORT_LOST);
    assert(s.job.state == WHP_FAX_JOB_UNKNOWN);
    reset(&f, &s);
    assert(whp_fax_transport_submit(&s) == WHP_FAX_TRANSPORT_OK);
    f.cancel_result = -1;
    assert(whp_fax_transport_cancel(&s) == WHP_FAX_TRANSPORT_LOST);
    assert(s.job.state == WHP_FAX_JOB_UNKNOWN);
    reset(&f, &s);
    assert(whp_fax_transport_submit(&s) == WHP_FAX_TRANSPORT_OK);
    assert(whp_fax_transport_cancel(&s) == WHP_FAX_TRANSPORT_OK);
    assert(event(&f, 42, WHP_FAX_EVENT_DEVICE_CANCELLED) ==
           WHP_FAX_TRANSPORT_OK);
    assert(s.job.state == WHP_FAX_JOB_CANCELLED);
    reset(&f, &s);
    assert(whp_fax_transport_submit(&s) == WHP_FAX_TRANSPORT_OK);
    assert(whp_fax_transport_cancel(&s) == WHP_FAX_TRANSPORT_OK);
    assert(event(&f, 42, WHP_FAX_EVENT_DEVICE_ACCEPTED) ==
           WHP_FAX_TRANSPORT_OK);
    assert(s.job.state == WHP_FAX_JOB_CANCEL_PENDING);
    assert(event(&f, 42, WHP_FAX_EVENT_DEVICE_DELIVERED) ==
           WHP_FAX_TRANSPORT_OK);
    assert(s.job.state == WHP_FAX_JOB_DELIVERED);
    puts("MFC-290C offline transport skeleton: provider, correlation, loss and cancellation checks passed");
    return 0;
}
