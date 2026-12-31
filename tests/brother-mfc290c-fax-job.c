#include "mfc290c_fax_job.h"
#include <assert.h>
#include <stdio.h>

static struct whp_fax_job new_job(void)
{
    struct whp_fax_job j = {WHP_FAX_JOB_PREPARED, 0, 0, 0};
    return j;
}

static void submit(struct whp_fax_job *j)
{
    assert(whp_fax_job_step(j, WHP_FAX_EVENT_QUEUE));
    assert(whp_fax_job_step(j, WHP_FAX_EVENT_RENDERED));
    assert(whp_fax_job_step(j, WHP_FAX_EVENT_BACKEND_SUBMITTED));
}

int main(void)
{
    struct whp_fax_job j = new_job();
    assert(!whp_fax_job_step(NULL, WHP_FAX_EVENT_QUEUE));
    assert(!whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_DELIVERED));
    assert(!whp_fax_job_step(&j, WHP_FAX_EVENT_CUPS_COMPLETED));
    assert(j.state == WHP_FAX_JOB_PREPARED);
    submit(&j);
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_CUPS_COMPLETED));
    assert(j.spooler_completed && j.state == WHP_FAX_JOB_SUBMITTED);
    assert(!whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_DELIVERED));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_ACCEPTED));
    assert(!whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_NEGOTIATING));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_DIALING));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_NEGOTIATING));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_DELIVERED));
    assert(j.state == WHP_FAX_JOB_DELIVERED);
    assert(!whp_fax_job_step(&j, WHP_FAX_EVENT_CANCEL_REQUEST));

    j = new_job();
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_QUEUE));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_CANCEL_REQUEST));
    assert(j.state == WHP_FAX_JOB_CANCELLED && !j.submission_started);

    j = new_job();
    submit(&j);
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_CANCEL_REQUEST));
    assert(j.state == WHP_FAX_JOB_CANCEL_PENDING);
    assert(!whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_DELIVERED));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_CANCELLED));
    assert(j.state == WHP_FAX_JOB_CANCELLED);

    j = new_job();
    submit(&j);
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_ACCEPTED));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_DIALING));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_NEGOTIATING));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_CANCEL_REQUEST));
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_DEVICE_DELIVERED));
    assert(j.state == WHP_FAX_JOB_DELIVERED); /* cancellation lost the race */

    j = new_job();
    submit(&j);
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_TRANSPORT_LOST));
    assert(j.state == WHP_FAX_JOB_UNKNOWN);
    assert(!whp_fax_job_step(&j, WHP_FAX_EVENT_QUEUE));

    j = new_job();
    assert(whp_fax_job_step(&j, WHP_FAX_EVENT_TRANSPORT_LOST));
    assert(j.state == WHP_FAX_JOB_FAILED && !j.submission_started);
    puts("MFC-290C offline fax job state: completion, cancel, and unknown-outcome guards passed");
    return 0;
}
