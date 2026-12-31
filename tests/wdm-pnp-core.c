/* Host tests for the WDM skeleton's Plug and Play rules. No Windows needed. */
#include "pnp_core.h"

struct step { enum whp_wdm_event event; int accepted; enum whp_wdm_state state; };

static int run(const struct step *steps, unsigned int count)
{
    struct whp_wdm_pnp pnp;
    unsigned int i;

    whp_wdm_pnp_init(&pnp);
    for (i = 0; i < count; ++i) {
        if (whp_wdm_pnp_apply(&pnp, steps[i].event) != steps[i].accepted ||
            pnp.state != steps[i].state ||
            whp_wdm_pnp_accepts_io(&pnp) != (pnp.state == WHP_WDM_STARTED))
            return 0;
    }
    return 1;
}
#define RUN(steps) run(steps, (unsigned int)(sizeof(steps) / sizeof((steps)[0])))

int main(void)
{
    static const struct step nt_rebalance[] = {
        {WHP_WDM_EVENT_START, 1, WHP_WDM_STARTED},
        {WHP_WDM_EVENT_START, 0, WHP_WDM_STARTED},
        {WHP_WDM_EVENT_QUERY_STOP, 1, WHP_WDM_STOP_PENDING},
        {WHP_WDM_EVENT_CANCEL_STOP, 1, WHP_WDM_STARTED},
        {WHP_WDM_EVENT_QUERY_STOP, 1, WHP_WDM_STOP_PENDING},
        {WHP_WDM_EVENT_STOP, 1, WHP_WDM_STOPPED},
        {WHP_WDM_EVENT_START, 1, WHP_WDM_STARTED},
        {WHP_WDM_EVENT_QUERY_REMOVE, 1, WHP_WDM_REMOVE_PENDING},
        {WHP_WDM_EVENT_REMOVE, 1, WHP_WDM_REMOVED},
        {WHP_WDM_EVENT_START, 0, WHP_WDM_REMOVED}
    };
    static const struct step win98_disable[] = {
        {WHP_WDM_EVENT_START, 1, WHP_WDM_STARTED},
        {WHP_WDM_EVENT_STOP, 1, WHP_WDM_STOPPED},   /* no query first */
        {WHP_WDM_EVENT_START, 1, WHP_WDM_STARTED},
        {WHP_WDM_EVENT_STOP, 1, WHP_WDM_STOPPED},
        {WHP_WDM_EVENT_REMOVE, 1, WHP_WDM_REMOVED}
    };
    static const struct step win98_failed_start[] = {
        {WHP_WDM_EVENT_STOP, 1, WHP_WDM_STOPPED},   /* never started */
        {WHP_WDM_EVENT_REMOVE, 1, WHP_WDM_REMOVED}
    };
    static const struct step stray_cancels[] = {
        {WHP_WDM_EVENT_CANCEL_STOP, 1, WHP_WDM_NOT_STARTED},
        {WHP_WDM_EVENT_CANCEL_REMOVE, 1, WHP_WDM_NOT_STARTED},
        {WHP_WDM_EVENT_QUERY_STOP, 1, WHP_WDM_NOT_STARTED},
        {WHP_WDM_EVENT_QUERY_REMOVE, 1, WHP_WDM_REMOVE_PENDING},
        {WHP_WDM_EVENT_QUERY_REMOVE, 1, WHP_WDM_REMOVE_PENDING},
        {WHP_WDM_EVENT_CANCEL_REMOVE, 1, WHP_WDM_NOT_STARTED},
        {WHP_WDM_EVENT_START, 1, WHP_WDM_STARTED},
        {WHP_WDM_EVENT_CANCEL_REMOVE, 1, WHP_WDM_STARTED}
    };
    static const struct step surprise[] = {
        {WHP_WDM_EVENT_START, 1, WHP_WDM_STARTED},
        {WHP_WDM_EVENT_SURPRISE_REMOVE, 1, WHP_WDM_SURPRISE_REMOVED},
        {WHP_WDM_EVENT_STOP, 1, WHP_WDM_SURPRISE_REMOVED},
        {WHP_WDM_EVENT_START, 0, WHP_WDM_SURPRISE_REMOVED},
        {WHP_WDM_EVENT_REMOVE, 1, WHP_WDM_REMOVED}
    };

    if (!RUN(nt_rebalance)) return 1;
    if (!RUN(win98_disable)) return 2;
    if (!RUN(win98_failed_start)) return 3;
    if (!RUN(stray_cancels)) return 4;
    if (!RUN(surprise)) return 5;
    return 0;
}
