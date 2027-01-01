#include "dos_dma.h"
#include "../../../common/whp_bytes.h"
#include <string.h>

static void put16(uint8_t *p, uint16_t n)
{
    p[0] = (uint8_t)n;
    p[1] = (uint8_t)(n >> 8);
}

static void put32(uint8_t *p, uint32_t n)
{
    put16(p, (uint16_t)n);
    put16(p + 2, (uint16_t)(n >> 16));
}

static int block_valid(const struct whp_dos_nic_block *b)
{
    uint32_t linear;
    if (!b || b->owned != 1 || b->length < WHP_DOS_NIC_ARENA_BYTES ||
        (uint32_t)b->offset + b->length > UINT32_C(0x10000) ||
        b->conventional_end > UINT32_C(0xa0000))
        return 0;
    linear = ((uint32_t)b->segment << 4) + b->offset;
    return linear >= UINT32_C(0x500) &&
           linear + b->length <= b->conventional_end;
}

static int layout_plan(struct whp_dos_nic_layout *out, uint32_t bus,
                       uint16_t length)
{
    struct whp_dos_nic_layout result;
    uint32_t aligned, used;
    if (bus == 0 || (uint32_t)(length - 1u) > UINT32_MAX - bus)
        return 0;
    /* CPU offset and physical bus address differ under a memory manager.
     * Align the physical address, never the segment pointer alone.
     */
    aligned = (0u - bus) & (WHP_DOS_NIC_RING_ALIGN - 1u);
    used = aligned + WHP_DOS_NIC_RING_ALIGN + WHP_DOS_NIC_RING_BYTES +
           2u * WHP_DOS_NIC_SLOTS * WHP_DOS_NIC_FRAME_BYTES;
    if (used > length)
        return 0;
    result.bus_base = bus;
    result.tx_ring = (uint16_t)aligned;
    result.rx_ring = (uint16_t)(aligned + WHP_DOS_NIC_RING_ALIGN);
    result.tx_buffers = (uint16_t)(result.rx_ring + WHP_DOS_NIC_RING_BYTES);
    result.rx_buffers = (uint16_t)(result.tx_buffers +
                         WHP_DOS_NIC_SLOTS * WHP_DOS_NIC_FRAME_BYTES);
    result.used = (uint16_t)used;
    *out = result;
    return 1;
}

enum whp_dos_nic_dma_result whp_dos_nic_dma_claim_vds(
    struct whp_dos_nic_dma *d, const struct whp_dos_nic_block *b,
    whp_dos_vds_call call, void *context, int provider_verified,
    int pci_dma_identity_verified)
{
    int rc;
    if (!d || !block_valid(b) || !call)
        return WHP_DOS_DMA_BAD_ARGUMENT;
    if (d->state != WHP_DOS_DMA_EMPTY)
        return WHP_DOS_DMA_BUSY;
    if (provider_verified != 1 || pci_dma_identity_verified != 1)
        return WHP_DOS_DMA_NO_MAPPING;
    memset(d->dds, 0, sizeof(d->dds));
    put32(d->dds, b->length);
    put32(d->dds + 4, b->offset);
    put16(d->dds + 8, b->segment);
    d->call = call;
    d->context = context;
    rc = call(context, WHP_DOS_VDS_LOCK, WHP_DOS_VDS_NO_BUFFER_REMAP, d->dds);
    if (rc == 1) {
        memset(d, 0, sizeof(*d)); /* CF set: no region locked. */
        return WHP_DOS_DMA_NO_MAPPING;
    }
    if (rc != 0) {
        d->state = WHP_DOS_DMA_VDS_UNCERTAIN;
        return WHP_DOS_DMA_UNCERTAIN;
    }
    /* Even malformed successful replies are locked until an explicit
     * successful unlock. A bounce buffer cannot serve live DMA rings.
     */
    d->state = WHP_DOS_DMA_VDS_HELD_INVALID;
    if (whp_le32(d->dds) != b->length ||
        whp_le32(d->dds + 4) != b->offset ||
        whp_le16(d->dds + 8) != b->segment) {
        /* Cannot safely unlock a different region than requested. */
        d->state = WHP_DOS_DMA_VDS_UNCERTAIN;
        return WHP_DOS_DMA_UNCERTAIN;
    }
    if (whp_le16(d->dds + 10) != 0 ||
        !layout_plan(&d->layout, whp_le32(d->dds + 12), b->length))
        return WHP_DOS_DMA_BAD_MAPPING;
    d->state = WHP_DOS_DMA_VDS_READY;
    return WHP_DOS_DMA_OK;
}

enum whp_dos_nic_dma_result whp_dos_nic_dma_claim_direct(
    struct whp_dos_nic_dma *d, const struct whp_dos_nic_block *b,
    int identity_verified)
{
    if (!d || !block_valid(b))
        return WHP_DOS_DMA_BAD_ARGUMENT;
    if (d->state != WHP_DOS_DMA_EMPTY)
        return WHP_DOS_DMA_BUSY;
    if (identity_verified != 1)
        return WHP_DOS_DMA_NO_MAPPING;
    if (!layout_plan(&d->layout, ((uint32_t)b->segment << 4) + b->offset,
                      b->length))
        return WHP_DOS_DMA_BAD_MAPPING;
    d->state = WHP_DOS_DMA_DIRECT;
    return WHP_DOS_DMA_OK;
}

enum whp_dos_nic_dma_result whp_dos_nic_dma_release(
    struct whp_dos_nic_dma *d, int quiesced)
{
    uint8_t reply[WHP_DOS_VDS_DDS_BYTES];
    int rc;
    if (!d || d->state == WHP_DOS_DMA_EMPTY)
        return WHP_DOS_DMA_BAD_ARGUMENT;
    if (d->state == WHP_DOS_DMA_VDS_UNCERTAIN)
        return WHP_DOS_DMA_UNCERTAIN;
    if (quiesced != 1)
        return WHP_DOS_DMA_NOT_QUIESCED;
    if (d->state == WHP_DOS_DMA_DIRECT) {
        memset(d, 0, sizeof(*d));
        return WHP_DOS_DMA_OK;
    }
    if (!d->call || (d->state != WHP_DOS_DMA_VDS_READY &&
                     d->state != WHP_DOS_DMA_VDS_HELD_INVALID))
        return WHP_DOS_DMA_BAD_ARGUMENT;
    /* The provider may change the packet on failure. Keep the original
     * lock receipt for retry. Unknown outcome must never be retried blindly.
     */
    memcpy(reply, d->dds, sizeof(reply));
    rc = d->call(d->context, WHP_DOS_VDS_UNLOCK, 0u, reply);
    if (rc == 1)
        return WHP_DOS_DMA_UNLOCK_FAILED;
    if (rc != 0) {
        d->state = WHP_DOS_DMA_VDS_UNCERTAIN;
        return WHP_DOS_DMA_UNCERTAIN;
    }
    memset(d, 0, sizeof(*d));
    return WHP_DOS_DMA_OK;
}
