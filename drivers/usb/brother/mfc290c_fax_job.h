/* Offline PC-FAX lifecycle policy. No dial, USB, CUPS or IPP I/O.
 * Transport events below are only for future authenticated device evidence.
 */
#ifndef WHP_MFC290C_FAX_JOB_H
#define WHP_MFC290C_FAX_JOB_H

enum whp_fax_job_state {
    WHP_FAX_JOB_PREPARED = 0,
    WHP_FAX_JOB_QUEUED,
    WHP_FAX_JOB_RENDERED,
    WHP_FAX_JOB_SUBMITTED,
    WHP_FAX_JOB_DEVICE_ACCEPTED,
    WHP_FAX_JOB_DIALING,
    WHP_FAX_JOB_NEGOTIATING,
    WHP_FAX_JOB_DELIVERED,
    WHP_FAX_JOB_FAILED,
    WHP_FAX_JOB_CANCEL_PENDING,
    WHP_FAX_JOB_CANCELLED,
    WHP_FAX_JOB_UNKNOWN
};

enum whp_fax_job_event {
    WHP_FAX_EVENT_QUEUE = 1,
    WHP_FAX_EVENT_RENDERED,
    WHP_FAX_EVENT_BACKEND_SUBMITTED,
    WHP_FAX_EVENT_CUPS_COMPLETED, /* queue result, not remote reception */
    WHP_FAX_EVENT_DEVICE_ACCEPTED,
    WHP_FAX_EVENT_DEVICE_DIALING,
    WHP_FAX_EVENT_DEVICE_NEGOTIATING,
    WHP_FAX_EVENT_DEVICE_DELIVERED, /* independently confirmed device result */
    WHP_FAX_EVENT_DEVICE_FAILED,
    WHP_FAX_EVENT_CANCEL_REQUEST,
    WHP_FAX_EVENT_DEVICE_CANCELLED,
    WHP_FAX_EVENT_TRANSPORT_LOST
};

struct whp_fax_job {
    enum whp_fax_job_state state;
    unsigned int submission_started;
    unsigned int spooler_completed;
    unsigned int device_accepted;
};

/* Start with { WHP_FAX_JOB_PREPARED, 0, 0, 0 }. Invalid, stale or
 * out-of-order transitions leave the state unchanged. No automatic retry.
 */
int whp_fax_job_step(struct whp_fax_job *job, enum whp_fax_job_event event);

#endif
