#include "win98se_pnp.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    struct whp_rtl8111e_win98se p;
    struct whp_rtl8111e_win98se_version v = {1, 5, 0, 1, 0};
    struct whp_rtl8111e_win98se_resources r = {0xf0000000u, 256, 11, 1};
    struct whp_rtl8111e_win98se_drain d = {1, 1, 1, 1, 1};
    struct whp_rtl8111e_pci_id id = {0x10ec, 0x8168, 2, 0};
    struct whp_rtl8111e_mp_ticket tx, rx, newer;
    const uint8_t mac[6] = {2, 1, 2, 3, 4, 5};
    unsigned int i;
    int *flags[] = {&d.dma_quiesced, &d.irq_synchronized,
                    &d.rings_unbound, &d.resources_released};
    whp_rtl8111e_win98se_construct(&p);
    assert(whp_rtl8111e_win98se_abi(&v));
    v.ndis_minor = 1; /* Windows XP is not Win98 SE. */
    assert(!whp_rtl8111e_win98se_abi(&v));
    v.ndis_minor = 0;
    v.wdm_minor = 5; /* Windows Me, not Win98 SE. */
    assert(!whp_rtl8111e_win98se_abi(&v));
    v.wdm_minor = 0;
    v.ndis_major = 4;
    v.ndis_minor = 1; /* Windows 98 first edition. */
    assert(!whp_rtl8111e_win98se_abi(&v));
    v.ndis_major = 5;
    v.ndis_minor = 0;
    v.is_win98se = 0;
    assert(whp_rtl8111e_win98se_begin_init(&p,&v,&r,&id,0x2c100000u,mac)
           == WHP_98_UNSUPPORTED_ABI);
    v.is_win98se = 1;
    r.mmio_base = UINT32_MAX - 254u;
    assert(!whp_rtl8111e_win98se_resources_valid(&r));
    r.mmio_base = UINT32_MAX - 255u;
    assert(whp_rtl8111e_win98se_resources_valid(&r));
    r.mmio_base = UINT64_C(0x100000000);
    assert(!whp_rtl8111e_win98se_resources_valid(&r));
    r.mmio_base = 0xf0000000u;
    r.mmio_length = 255;
    assert(whp_rtl8111e_win98se_begin_init(&p,&v,&r,&id,0x2c100000u,mac)
           == WHP_98_BAD_RESOURCES);
    r.mmio_length = 256;
    r.irq_level_sensitive = 0;
    assert(!whp_rtl8111e_win98se_resources_valid(&r));
    r.irq_level_sensitive = 1;
    r.irq_vector = 0;
    assert(!whp_rtl8111e_win98se_resources_valid(&r));
    r.irq_vector = 11;
    assert(whp_rtl8111e_win98se_begin_init(&p,&v,&r,&id,0x2c100000u,mac)
           == WHP_98_OK);
    assert(whp_rtl8111e_mp_finish_init(&p.mp,1) == WHP_MP_OK);
    assert(whp_rtl8111e_mp_tx_begin(&p.mp,&tx) == WHP_MP_OK);
    assert(whp_rtl8111e_mp_rx_begin(&p.mp,&rx) == WHP_MP_OK);
    assert(whp_rtl8111e_win98se_begin_stop(&p,WHP_98_STOP_SUSPEND) == WHP_98_OK);
    assert(whp_rtl8111e_mp_tx_begin(&p.mp,&newer) == WHP_MP_BAD_STATE);
    assert(whp_rtl8111e_win98se_finish_stop(&p,&d) == WHP_98_DRAIN_PENDING);
    assert(whp_rtl8111e_mp_tx_retire(&p.mp,tx) == WHP_MP_OK);
    assert(whp_rtl8111e_mp_rx_retire(&p.mp,rx) == WHP_MP_OK);
    for (i=0; i<sizeof(flags)/sizeof(flags[0]); ++i) {
        *flags[i] = 0;
        assert(whp_rtl8111e_win98se_finish_stop(&p,&d) == WHP_98_DRAIN_PENDING);
        *flags[i] = 1;
    }
    d.passive_level = 0;
    assert(whp_rtl8111e_win98se_finish_stop(&p,&d) == WHP_98_PASSIVE_REQUIRED);
    d.passive_level = 1;
    assert(whp_rtl8111e_win98se_finish_stop(&p,&d) == WHP_98_OK);
    assert(!whp_rtl8111e_win98se_device_present(&p));
    /* Resume may receive relocated resources and must revalidate them. */
    r.mmio_base = 0;
    assert(whp_rtl8111e_win98se_begin_init(&p,&v,&r,&id,0x2c100000u,mac)
           == WHP_98_BAD_RESOURCES);
    r.mmio_base = 0xe0000000u;
    assert(whp_rtl8111e_win98se_begin_init(&p,&v,&r,&id,0x2c100000u,mac)
           == WHP_98_OK);
    assert(whp_rtl8111e_mp_finish_init(&p.mp,1) == WHP_MP_OK);
    assert(whp_rtl8111e_mp_tx_begin(&p.mp,&newer) == WHP_MP_OK);
    assert(newer.serial != tx.serial);
    assert(whp_rtl8111e_mp_tx_retire(&p.mp,tx) == WHP_MP_BAD_TOKEN);
    assert(whp_rtl8111e_win98se_begin_stop(&p,WHP_98_STOP_SUSPEND) == WHP_98_OK);
    assert(whp_rtl8111e_win98se_begin_stop(&p,WHP_98_STOP_REMOVE) == WHP_98_OK);
    assert(!whp_rtl8111e_win98se_device_present(&p));
    assert(whp_rtl8111e_win98se_finish_stop(&p,&d) == WHP_98_DRAIN_PENDING);
    assert(whp_rtl8111e_mp_tx_retire(&p.mp,newer) == WHP_MP_OK);
    assert(whp_rtl8111e_win98se_finish_stop(&p,&d) == WHP_98_OK);
    assert(whp_rtl8111e_win98se_begin_init(&p,&v,&r,&id,0x2c100000u,mac)
           == WHP_98_BAD_STATE);
    puts("RTL8111E Win98 SE: ABI/resource admission, drain, passive completion and removal checks passed");
    return 0;
}
