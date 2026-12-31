#include "win98se_pnp.h"

int whp_rtl8111e_win98se_abi(
    const struct whp_rtl8111e_win98se_version *v)
{
    return v && v->is_win98se == 1 &&
        v->ndis_major == 5u && v->ndis_minor == 0u &&
        v->wdm_major == 1u && v->wdm_minor == 0u;
}

int whp_rtl8111e_win98se_resources_valid(
    const struct whp_rtl8111e_win98se_resources *r)
{
    /* Initial conservative 32-bit MMIO window and PCI level IRQ policy.
     * 256 bytes is our minimum legacy register aperture, not a claim
     * about the size or particular BAR allocated by the hardware.
     */
    return r && r->mmio_base != 0 && r->mmio_base <= UINT32_MAX &&
        r->mmio_length >= 256u &&
        (uint64_t)(r->mmio_length - 1u) <= UINT32_MAX - r->mmio_base &&
        r->irq_vector != 0u && r->irq_level_sensitive == 1;
}

void whp_rtl8111e_win98se_construct(struct whp_rtl8111e_win98se *p)
{
    if (p) {
        whp_rtl8111e_mp_construct(&p->mp);
        p->stop = WHP_98_STOP_NONE;
    }
}

enum whp_rtl8111e_win98se_result whp_rtl8111e_win98se_begin_init(
    struct whp_rtl8111e_win98se *p,
    const struct whp_rtl8111e_win98se_version *version,
    const struct whp_rtl8111e_win98se_resources *resources,
    const struct whp_rtl8111e_pci_id *pci, uint32_t txconfig,
    const uint8_t mac[6])
{
    enum whp_rtl8111e_mp_result result;
    if (!p || p->stop == WHP_98_STOP_REMOVE ||
        p->mp.state != WHP_MP_HALTED)
        return WHP_98_BAD_STATE;
    if (!whp_rtl8111e_win98se_abi(version))
        return WHP_98_UNSUPPORTED_ABI;
    if (!whp_rtl8111e_win98se_resources_valid(resources))
        return WHP_98_BAD_RESOURCES;
    result = whp_rtl8111e_mp_begin_init(&p->mp, pci, txconfig, mac);
    if (result == WHP_MP_UNSUPPORTED)
        return WHP_98_UNSUPPORTED_DEVICE;
    if (result != WHP_MP_OK)
        return WHP_98_BAD_STATE;
    p->stop = WHP_98_STOP_NONE;
    return WHP_98_OK;
}

enum whp_rtl8111e_win98se_result whp_rtl8111e_win98se_begin_stop(
    struct whp_rtl8111e_win98se *p, enum whp_rtl8111e_win98se_stop reason)
{
    if (!p || (reason != WHP_98_STOP_SUSPEND && reason != WHP_98_STOP_REMOVE))
        return WHP_98_BAD_STATE;
    if (p->stop == WHP_98_STOP_REMOVE)
        return reason == WHP_98_STOP_REMOVE ? WHP_98_OK : WHP_98_BAD_STATE;
    if (p->mp.state == WHP_MP_HALTING) {
        if (reason == WHP_98_STOP_REMOVE) {
            p->stop = reason;
            return WHP_98_OK;
        }
        return p->stop == reason ? WHP_98_OK : WHP_98_BAD_STATE;
    }
    if (p->mp.state == WHP_MP_HALTED && reason == WHP_98_STOP_REMOVE) {
        p->stop = reason;
        return WHP_98_OK;
    }
    if (whp_rtl8111e_mp_begin_halt(&p->mp) != WHP_MP_OK)
        return WHP_98_BAD_STATE;
    p->stop = reason;
    return WHP_98_OK;
}

enum whp_rtl8111e_win98se_result whp_rtl8111e_win98se_finish_stop(
    struct whp_rtl8111e_win98se *p,
    const struct whp_rtl8111e_win98se_drain *d)
{
    if (!p || !d || p->stop == WHP_98_STOP_NONE ||
        p->mp.state != WHP_MP_HALTING)
        return WHP_98_BAD_STATE;
    /* Win98/Me power IRPs must be completed at PASSIVE_LEVEL. This is a
     * conservative project completion gate for either kind of stop.
     */
    if (d->passive_level != 1)
        return WHP_98_PASSIVE_REQUIRED;
    if (d->dma_quiesced != 1 || d->irq_synchronized != 1 ||
        d->rings_unbound != 1 || d->resources_released != 1 ||
        p->mp.tx_pending || p->mp.rx_pending)
        return WHP_98_DRAIN_PENDING;
    return whp_rtl8111e_mp_finish_halt(&p->mp) == WHP_MP_OK ?
        WHP_98_OK : WHP_98_BAD_STATE;
}

int whp_rtl8111e_win98se_device_present(
    const struct whp_rtl8111e_win98se *p)
{
    return p && p->stop != WHP_98_STOP_REMOVE &&
        p->mp.state != WHP_MP_HALTED;
}
