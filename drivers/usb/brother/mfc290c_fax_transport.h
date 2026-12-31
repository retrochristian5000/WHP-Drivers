/* Host-neutral PC-FAX transport skeleton. No live provider is shipped.
 * The interface deliberately carries only synthetic/job correlation IDs,
 * not phone numbers, documents or guessed Brother USB command bytes.
 */
#ifndef WHP_MFC290C_FAX_TRANSPORT_H
#define WHP_MFC290C_FAX_TRANSPORT_H

#include "mfc290c_fax.h"
#include "mfc290c_fax_job.h"

enum whp_fax_transport_result {
    WHP_FAX_TRANSPORT_INVALID = 0,
    WHP_FAX_TRANSPORT_OK,
    WHP_FAX_TRANSPORT_UNAVAILABLE,
    WHP_FAX_TRANSPORT_WAITING,
    WHP_FAX_TRANSPORT_STALE,
    WHP_FAX_TRANSPORT_LOST
};

struct whp_fax_transport_event {
    uint64_t job_id;
    enum whp_fax_job_event event;
};

/* Test seam for an asynchronous transport. A future production provider
 * must separately implement authenticated device I/O, document encoding,
 * recipient authorization, bounded waits and exclusive device ownership.
 * No provider is discoverable/auto-selected by this module.
 *
 * start/cancel: 1 means request accepted by the provider, not the device.
 * Any other result is ambiguous once the callback has been entered.
 * poll: 1 event, 0 no event, other result transport lost.
 * Callbacks must not reenter the session. Serialize all session operations.
 */
struct whp_fax_transport_ops {
    int (*start)(void *context, uint64_t job_id);
    int (*poll)(void *context, struct whp_fax_transport_event *event);
    int (*cancel)(void *context, uint64_t job_id);
};

struct whp_fax_transport {
    struct whp_fax_job job;
    uint64_t job_id;
    const struct whp_fax_transport_ops *ops;
    void *context;
};

/* Initialize fresh storage only, with a nonzero unique job ID supplied by
 * the owner. NULL ops means deliberately unavailable (production default).
 * The ops table and context must outlive the session.
 */
int whp_fax_transport_init(struct whp_fax_transport *session,
    uint64_t job_id, const struct whp_mfc290c_pc_fax_document *document,
    const struct whp_fax_transport_ops *ops, void *context);

int whp_fax_transport_available(const struct whp_fax_transport *session);
enum whp_fax_transport_result whp_fax_transport_submit(
    struct whp_fax_transport *session);
enum whp_fax_transport_result whp_fax_transport_poll(
    struct whp_fax_transport *session);
enum whp_fax_transport_result whp_fax_transport_cancel(
    struct whp_fax_transport *session);

#endif
