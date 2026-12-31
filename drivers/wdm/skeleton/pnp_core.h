/* WHP WDM skeleton: Plug and Play state rules, with no OS headers or calls.
 *
 * Shared by Windows 98 SE, Me, 2000, XP and later 32-bit Windows. The rules
 * accept both orderings Microsoft documents:
 *   - Windows 2000 and later query before every stop.
 *   - Windows 98/Me also stop with no query, on disable or a failed start.
 * https://learn.microsoft.com/windows-hardware/drivers/kernel/irp-mn-stop-device
 */
#ifndef WHP_WDM_PNP_CORE_H
#define WHP_WDM_PNP_CORE_H

enum whp_wdm_state {
    WHP_WDM_NOT_STARTED = 0,
    WHP_WDM_STARTED,
    WHP_WDM_STOP_PENDING,
    WHP_WDM_STOPPED,
    WHP_WDM_REMOVE_PENDING,
    WHP_WDM_SURPRISE_REMOVED,
    WHP_WDM_REMOVED
};

enum whp_wdm_event {
    WHP_WDM_EVENT_START = 0,      /* lower drivers already started */
    WHP_WDM_EVENT_QUERY_STOP,
    WHP_WDM_EVENT_CANCEL_STOP,
    WHP_WDM_EVENT_STOP,
    WHP_WDM_EVENT_QUERY_REMOVE,
    WHP_WDM_EVENT_CANCEL_REMOVE,
    WHP_WDM_EVENT_SURPRISE_REMOVE,
    WHP_WDM_EVENT_REMOVE
};

struct whp_wdm_pnp {
    volatile enum whp_wdm_state state;
    enum whp_wdm_state before_query; /* restored if a query is cancelled */
};

void whp_wdm_pnp_init(struct whp_wdm_pnp *pnp);

/* Returns 1 if accepted, 0 if refused (the state is then unchanged).
 * Stop and remove are never refused: Windows does not allow it.
 */
int whp_wdm_pnp_apply(struct whp_wdm_pnp *pnp, enum whp_wdm_event event);

/* Returns 1 only while the device is started. A driver for real hardware
 * should queue, not refuse, requests while a stop is pending.
 */
int whp_wdm_pnp_accepts_io(const struct whp_wdm_pnp *pnp);

#endif
