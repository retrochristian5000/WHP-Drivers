/* Windows 98 SE NDIS 5.0 / WDM 1.00 adapter policy.
 * Host-neutral, not a WDM or NDIS header, no I/O or IRP dispatch.
 * All operations require the same serialization as miniport_core.
 */
#ifndef WHP_RTL8111E_WIN98SE_PNP_H
#define WHP_RTL8111E_WIN98SE_PNP_H
#include "miniport_core.h"

struct whp_rtl8111e_win98se_version {
    /* Product identity must be established separately from WDM version. */
    int is_win98se;
    unsigned int ndis_major, ndis_minor;
    unsigned int wdm_major, wdm_minor;
};

/* Normalized OS-assigned resource record selected for this NIC, NOT raw
 * PCI BAR or IRQ-line bytes, and NOT a CM/NDIS resource structure ABI.
 * Mapping and IRQ registration require the real historical NDIS adapter.
 */
struct whp_rtl8111e_win98se_resources {
    uint64_t mmio_base;
    uint32_t mmio_length;
    uint32_t irq_vector;
    int irq_level_sensitive;
};

enum whp_rtl8111e_win98se_result {
    WHP_98_OK = 0,
    WHP_98_BAD_STATE,
    WHP_98_UNSUPPORTED_ABI,
    WHP_98_BAD_RESOURCES,
    WHP_98_DRAIN_PENDING,
    WHP_98_PASSIVE_REQUIRED,
    WHP_98_UNSUPPORTED_DEVICE
};

enum whp_rtl8111e_win98se_stop {
    WHP_98_STOP_NONE = 0,
    WHP_98_STOP_SUSPEND,
    WHP_98_STOP_REMOVE
};

struct whp_rtl8111e_win98se {
    struct whp_rtl8111e_mp mp;
    enum whp_rtl8111e_win98se_stop stop;
};

/* Evidence from the future OS adapter, not a replacement for those
 * operations. Never report these flags before the actual work completes.
 */
struct whp_rtl8111e_win98se_drain {
    int dma_quiesced;
    int irq_synchronized;
    int rings_unbound;
    int resources_released;
    int passive_level;
};

int whp_rtl8111e_win98se_abi(
    const struct whp_rtl8111e_win98se_version *version);
int whp_rtl8111e_win98se_resources_valid(
    const struct whp_rtl8111e_win98se_resources *resources);

/* Construct once; a resume reuses the core and its ticket serials. */
void whp_rtl8111e_win98se_construct(struct whp_rtl8111e_win98se *p);
enum whp_rtl8111e_win98se_result whp_rtl8111e_win98se_begin_init(
    struct whp_rtl8111e_win98se *p,
    const struct whp_rtl8111e_win98se_version *version,
    const struct whp_rtl8111e_win98se_resources *resources,
    const struct whp_rtl8111e_pci_id *pci, uint32_t txconfig,
    const uint8_t mac[6]);

/* Conservative halt/reinitialize policy: no claimed wake-on-LAN,
 * NO_HALT_ON_SUSPEND or NT-only surprise-removal callback support.
 * An observed removal supersedes a pending suspend permanently.
 */
enum whp_rtl8111e_win98se_result whp_rtl8111e_win98se_begin_stop(
    struct whp_rtl8111e_win98se *p, enum whp_rtl8111e_win98se_stop reason);
enum whp_rtl8111e_win98se_result whp_rtl8111e_win98se_finish_stop(
    struct whp_rtl8111e_win98se *p,
    const struct whp_rtl8111e_win98se_drain *drain);

/* Whether device access is still a candidate (not permission to do I/O).
 * Remove must immediately suppress register/IRQ access; a new physical
 * device requires a fresh instance, not a reset of the removed instance.
 */
int whp_rtl8111e_win98se_device_present(
    const struct whp_rtl8111e_win98se *p);
#endif
