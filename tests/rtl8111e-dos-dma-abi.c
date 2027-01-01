/* Executed via actual OpenWatcom linked MZ, with no DOS/BIOS calls. */
#include "dos_dma.h"
#include <string.h>

static int mock_common(void *cookie, uint16_t ax, uint16_t dx, uint8_t dds[16],
                       uint16_t flags)
{
    unsigned int *calls = cookie;
    ++*calls;
    if (ax == 0x8103u && dx == flags) {
        if (dds[0] != 0 || dds[1] != 0x33u ||
            dds[4] != 0x23u || dds[5] != 1u ||
            dds[8] != 0 || dds[9] != 0x20u)
            return 1;
        dds[12] = 0x23u; dds[13] = 1u; dds[14] = 0; dds[15] = flags == 0x010cu ? 0x90u : 0x80u;
        return 0;
    }
    if (ax == 0x8104u && dx == 0 && dds[15] == (flags == 0x010cu ? 0x90u : 0x80u))
        return 0;
    return 1;
}

static int mock(void *cookie, uint16_t ax, uint16_t dx, uint8_t dds[16])
{
    return mock_common(cookie, ax, dx, dds, 0x000cu);
}
static int mock_max(void *cookie, uint16_t ax, uint16_t dx, uint8_t dds[16])
{
    return mock_common(cookie, ax, dx, dds, 0x010cu);
}

int whp_dos_dma_abi_test(void)
{
    struct whp_dos_nic_dma d;
    struct whp_dos_nic_block b;
    unsigned int calls = 0;
    struct whp_dos_max_vds_evidence max;
    memset(&d, 0, sizeof(d));
    b.segment = 0x2000u; b.offset = 0x123u;
    b.length = WHP_DOS_NIC_ARENA_BYTES;
    b.owned = 1; b.conventional_end = 0xa0000UL;
    if (whp_dos_nic_dma_claim_vds(&d, &b, mock, &calls, 1, 1) != WHP_DOS_DMA_OK ||
        d.layout.bus_base != 0x80000123UL || d.layout.tx_ring != 0xddu ||
        calls != 1u)
        return 1;
    if (whp_dos_nic_dma_release(&d, 0) != WHP_DOS_DMA_NOT_QUIESCED || calls != 1u)
        return 2;
    if (whp_dos_nic_dma_release(&d, 1) != WHP_DOS_DMA_OK || calls != 2u)
        return 3;
    if (whp_dos_nic_dma_claim_direct(&d, &b, 1) != WHP_DOS_DMA_OK ||
        d.layout.bus_base != 0x20123UL)
        return 4;
    if (whp_dos_nic_dma_release(&d, 1) != WHP_DOS_DMA_OK)
        return 5;
    max.version = 0x0101u; max.product = 0x4560u;
    max.live_386max_provider_verified = 1; max.resident_after_manager = 1;
    max.stable_v86_mapping = 1; max.nic_bus_translation_verified = 1;
    if (whp_dos_nic_dma_claim_386max(&d, &b, mock_max, &calls, &max) != WHP_DOS_DMA_OK ||
        d.layout.bus_base != 0x90000123UL || d.layout.tx_ring != 0xddu ||
        calls != 3u)
        return 6;
    if (whp_dos_nic_dma_release(&d, 1) != WHP_DOS_DMA_OK || calls != 4u)
        return 7;
    return 0;
}
int main(void)
{
    return whp_dos_dma_abi_test();
}
