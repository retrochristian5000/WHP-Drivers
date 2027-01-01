#include "dos_dma.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { ++checks; if (!(expr)) { \
    fprintf(stderr, "DOS DMA line %d: %s\n", __LINE__, #expr); return 1; \
} } while (0)
struct fixture {
    unsigned calls, locks, unlocks, bad_request;
    int lock_rc, unlock_rc;
    uint32_t bus, returned_length;
    uint16_t buffer_id;
    uint8_t saved[16];
};
static uint32_t le32(const uint8_t *b)
{
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
           ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
static void put32(uint8_t *b, uint32_t n)
{
    unsigned int i;
    for (i = 0; i < 4u; ++i) b[i] = (uint8_t)(n >> (8u * i));
}
static int vds(void *context, uint16_t ax, uint16_t dx, uint8_t dds[16])
{
    struct fixture *f = context;
    ++f->calls;
    if (ax == 0x8103u) {
        ++f->locks;
        if (dx != 0x000cu || le32(dds) != WHP_DOS_NIC_ARENA_BYTES ||
            le32(dds + 4) != 0x123u || dds[8] != 0x00u ||
            dds[9] != 0x20u || le32(dds + 10) || dds[14] || dds[15])
            ++f->bad_request;
        put32(dds, f->returned_length);
        dds[10] = (uint8_t)f->buffer_id;
        dds[11] = (uint8_t)(f->buffer_id >> 8);
        put32(dds + 12, f->bus);
        memcpy(f->saved, dds, 16u);
        return f->lock_rc;
    }
    ++f->unlocks;
    if (ax != 0x8104u || dx || memcmp(dds, f->saved, 16u))
        ++f->bad_request;
    memset(dds, 0x5a, 16u);  /* provider mutates request on failure */
    return f->unlock_rc;
}
int main(void)
{
    struct whp_dos_nic_dma d = {0};
    struct whp_dos_nic_block b = {0x2000u, 0x123u, WHP_DOS_NIC_ARENA_BYTES,
                                  0xa0000UL, 1};
    struct fixture f = {0};
    unsigned int checks = 0, i;
    f.returned_length = b.length;
    f.bus = 0x80000123UL;
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 0, 1) == WHP_DOS_DMA_NO_MAPPING);
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 0) == WHP_DOS_DMA_NO_MAPPING);
    CHECK(whp_dos_nic_dma_claim_direct(&d, &b, 0) == WHP_DOS_DMA_NO_MAPPING);
    CHECK(f.calls == 0 && d.state == WHP_DOS_DMA_EMPTY);
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_OK);
    CHECK(d.state == WHP_DOS_DMA_VDS_READY && f.locks == 1u);
    CHECK(d.layout.bus_base == f.bus && d.layout.tx_ring == 0xddu);
    CHECK(((d.layout.bus_base + d.layout.tx_ring) & 255u) == 0);
    CHECK(((d.layout.bus_base + d.layout.rx_ring) & 255u) == 0);
    CHECK(d.layout.rx_ring == d.layout.tx_ring + 256u);
    CHECK(d.layout.tx_buffers >= d.layout.rx_ring + WHP_DOS_NIC_RING_BYTES);
    CHECK(d.layout.rx_buffers == d.layout.tx_buffers + 6144u);
    CHECK(d.layout.used == d.layout.rx_buffers + 6144u && d.layout.used <= b.length);
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_BUSY);
    CHECK(whp_dos_nic_dma_release(&d, 0) == WHP_DOS_DMA_NOT_QUIESCED);
    CHECK(f.calls == 1u);
    f.unlock_rc = 1;
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_UNLOCK_FAILED);
    CHECK(d.state == WHP_DOS_DMA_VDS_READY && !memcmp(d.dds, f.saved, 16u));
    f.unlock_rc = 0;
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_OK);
    CHECK(d.state == WHP_DOS_DMA_EMPTY && f.unlocks == 2u && !f.bad_request);

    /* All 256 physical base alignments, independent of CPU segmentation. */
    for (i = 0; i < 256u; ++i) {
        f.bus = 0x40000UL + i;
        CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_OK);
        CHECK(((f.bus + d.layout.tx_ring) & 255u) == 0);
        CHECK(((f.bus + d.layout.rx_ring) & 255u) == 0);
        CHECK(d.layout.used <= b.length);
        CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_OK);
    }
    CHECK(!f.bad_request);

    f.bus = 0xfffffff0UL;
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_BAD_MAPPING);
    CHECK(d.state == WHP_DOS_DMA_VDS_HELD_INVALID);
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_OK);
    f.bus = 0;
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_BAD_MAPPING);
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_OK);
    f.bus = 0x30000UL; f.buffer_id = 7u;
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_BAD_MAPPING);
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_OK);
    f.buffer_id = 0; f.returned_length = b.length - 1u;
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_UNCERTAIN);
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_UNCERTAIN);
    memset(&d, 0, sizeof(d)); /* independent fixture; do not release live memory */

    f.lock_rc = 1;
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_NO_MAPPING);
    CHECK(d.state == WHP_DOS_DMA_EMPTY);
    CHECK(whp_dos_nic_dma_claim_direct(&d, &b, 1) == WHP_DOS_DMA_OK);
    CHECK(d.layout.bus_base == 0x20123UL && d.layout.tx_ring == 0xddu);
    CHECK(whp_dos_nic_dma_release(&d, 0) == WHP_DOS_DMA_NOT_QUIESCED);
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_OK);
    b.owned = 0;
    CHECK(whp_dos_nic_dma_claim_direct(&d, &b, 1) == WHP_DOS_DMA_BAD_ARGUMENT);
    b.owned = 1; b.offset = 0xff00u;
    CHECK(whp_dos_nic_dma_claim_direct(&d, &b, 1) == WHP_DOS_DMA_BAD_ARGUMENT);
    b.offset = 0x123u; b.conventional_end = 0x21000UL;
    CHECK(whp_dos_nic_dma_claim_direct(&d, &b, 1) == WHP_DOS_DMA_BAD_ARGUMENT);
    b.conventional_end = 0xa0000UL; b.segment = 0xa000u;
    CHECK(whp_dos_nic_dma_claim_direct(&d, &b, 1) == WHP_DOS_DMA_BAD_ARGUMENT);
    b.segment = 0x2000u;
    f.lock_rc = -1;
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_UNCERTAIN);
    CHECK(d.state == WHP_DOS_DMA_VDS_UNCERTAIN);
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_UNCERTAIN);
    CHECK(whp_dos_nic_dma_claim_direct(&d, &b, 1) == WHP_DOS_DMA_BUSY);
    memset(&d, 0, sizeof(d)); /* new independent simulated instance */
    f.lock_rc = 0; f.returned_length = b.length; f.unlock_rc = -1;
    CHECK(whp_dos_nic_dma_claim_vds(&d, &b, vds, &f, 1, 1) == WHP_DOS_DMA_OK);
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_UNCERTAIN);
    CHECK(whp_dos_nic_dma_release(&d, 1) == WHP_DOS_DMA_UNCERTAIN);
    CHECK(!f.bad_request);
    printf("RTL8111E DOS DMA: %u checks passed\n", checks);
    return 0;
}
