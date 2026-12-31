#include "pnp_core.h"

void whp_wdm_pnp_init(struct whp_wdm_pnp *pnp)
{
    pnp->state = WHP_WDM_NOT_STARTED;
    pnp->before_query = WHP_WDM_NOT_STARTED;
}

int whp_wdm_pnp_accepts_io(const struct whp_wdm_pnp *pnp)
{
    return pnp->state == WHP_WDM_STARTED;
}

int whp_wdm_pnp_apply(struct whp_wdm_pnp *pnp, enum whp_wdm_event event)
{
    enum whp_wdm_state state = pnp->state;

    if (event == WHP_WDM_EVENT_REMOVE) {
        pnp->state = WHP_WDM_REMOVED;
        return 1;
    }
    if (state == WHP_WDM_REMOVED || state == WHP_WDM_SURPRISE_REMOVED)
        return event == WHP_WDM_EVENT_STOP ||
               event == WHP_WDM_EVENT_SURPRISE_REMOVE;

    switch (event) {
    case WHP_WDM_EVENT_START:
        if (state != WHP_WDM_NOT_STARTED && state != WHP_WDM_STOPPED)
            return 0;
        pnp->state = WHP_WDM_STARTED;
        return 1;
    case WHP_WDM_EVENT_QUERY_STOP:
        /* Nothing to release unless started, so agree without a change. */
        if (state == WHP_WDM_STARTED) {
            pnp->before_query = state;
            pnp->state = WHP_WDM_STOP_PENDING;
        }
        return 1;
    case WHP_WDM_EVENT_CANCEL_STOP:
        /* Can arrive with no query seen, if another driver refused it. */
        if (state == WHP_WDM_STOP_PENDING)
            pnp->state = pnp->before_query;
        return 1;
    case WHP_WDM_EVENT_STOP:
        pnp->state = WHP_WDM_STOPPED;
        return 1;
    case WHP_WDM_EVENT_QUERY_REMOVE:
        if (state != WHP_WDM_REMOVE_PENDING) {
            pnp->before_query = state;
            pnp->state = WHP_WDM_REMOVE_PENDING;
        }
        return 1;
    case WHP_WDM_EVENT_CANCEL_REMOVE:
        if (state == WHP_WDM_REMOVE_PENDING)
            pnp->state = pnp->before_query;
        return 1;
    case WHP_WDM_EVENT_SURPRISE_REMOVE:
        pnp->state = WHP_WDM_SURPRISE_REMOVED;
        return 1;
    default:
        return 0;
    }
}
