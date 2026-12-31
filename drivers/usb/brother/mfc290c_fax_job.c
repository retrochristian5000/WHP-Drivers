#include "mfc290c_fax_job.h"
#include <stddef.h>

int whp_fax_job_step(struct whp_fax_job *j, enum whp_fax_job_event event)
{
    if (!j || j->state < WHP_FAX_JOB_PREPARED ||
        j->state > WHP_FAX_JOB_UNKNOWN)
        return 0;
    if (j->state == WHP_FAX_JOB_DELIVERED || j->state == WHP_FAX_JOB_FAILED ||
        j->state == WHP_FAX_JOB_CANCELLED || j->state == WHP_FAX_JOB_UNKNOWN)
        return 0;
    switch (event) {
    case WHP_FAX_EVENT_QUEUE:
        if (j->state != WHP_FAX_JOB_PREPARED) return 0;
        j->state = WHP_FAX_JOB_QUEUED;
        return 1;
    case WHP_FAX_EVENT_RENDERED:
        if (j->state != WHP_FAX_JOB_QUEUED) return 0;
        j->state = WHP_FAX_JOB_RENDERED;
        return 1;
    case WHP_FAX_EVENT_BACKEND_SUBMITTED:
        if (j->state != WHP_FAX_JOB_RENDERED) return 0;
        j->submission_started = 1u;
        j->state = WHP_FAX_JOB_SUBMITTED;
        return 1;
    case WHP_FAX_EVENT_CUPS_COMPLETED:
        if (!j->submission_started) return 0;
        j->spooler_completed = 1u;
        return 1; /* Never advance device or fax terminal state. */
    case WHP_FAX_EVENT_DEVICE_ACCEPTED:
        if (j->state == WHP_FAX_JOB_CANCEL_PENDING) {
            /* Submission and cancellation can cross on the wire. Keep
             * cancellation pending while recording late acceptance. */
            if (j->device_accepted) return 0;
            j->device_accepted = 1u;
            return 1;
        }
        if (j->state != WHP_FAX_JOB_SUBMITTED) return 0;
        j->device_accepted = 1u;
        j->state = WHP_FAX_JOB_DEVICE_ACCEPTED;
        return 1;
    case WHP_FAX_EVENT_DEVICE_DIALING:
        if (j->state != WHP_FAX_JOB_DEVICE_ACCEPTED) return 0;
        j->state = WHP_FAX_JOB_DIALING;
        return 1;
    case WHP_FAX_EVENT_DEVICE_NEGOTIATING:
        if (j->state != WHP_FAX_JOB_DIALING) return 0;
        j->state = WHP_FAX_JOB_NEGOTIATING;
        return 1;
    case WHP_FAX_EVENT_DEVICE_DELIVERED:
        if (!j->device_accepted) return 0;
        if (j->state != WHP_FAX_JOB_NEGOTIATING &&
            j->state != WHP_FAX_JOB_CANCEL_PENDING) return 0;
        j->state = WHP_FAX_JOB_DELIVERED;
        return 1;
    case WHP_FAX_EVENT_DEVICE_FAILED:
        if (!j->submission_started) return 0;
        j->state = WHP_FAX_JOB_FAILED;
        return 1;
    case WHP_FAX_EVENT_CANCEL_REQUEST:
        if (j->state == WHP_FAX_JOB_CANCEL_PENDING) return 0;
        j->state = j->submission_started ? WHP_FAX_JOB_CANCEL_PENDING :
                                           WHP_FAX_JOB_CANCELLED;
        return 1;
    case WHP_FAX_EVENT_DEVICE_CANCELLED:
        if (j->state != WHP_FAX_JOB_CANCEL_PENDING) return 0;
        j->state = WHP_FAX_JOB_CANCELLED;
        return 1;
    case WHP_FAX_EVENT_TRANSPORT_LOST:
        /* After submission, there might have been a fax already. No
         * retry and no assertion of failure/success without evidence. */
        j->state = j->submission_started ? WHP_FAX_JOB_UNKNOWN :
                                           WHP_FAX_JOB_FAILED;
        return 1;
    default:
        return 0;
    }
}
