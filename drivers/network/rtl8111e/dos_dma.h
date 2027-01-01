/* Real-mode DOS DMA arena policy, independent of NDIS 3/5 and Windows.
 * No NIC register access, DOS allocation or actual VDS interrupts here.
 */
#ifndef WHP_RTL8111E_DOS_DMA_H
#define WHP_RTL8111E_DOS_DMA_H
#include <stdint.h>

#define WHP_DOS_NIC_SLOTS 4u
#define WHP_DOS_NIC_FRAME_BYTES 1536u
#define WHP_DOS_NIC_RING_BYTES (WHP_DOS_NIC_SLOTS * 16u)
#define WHP_DOS_NIC_RING_ALIGN 256u
/* Two aligned rings and eight normal Ethernet frame buffers. */
#define WHP_DOS_NIC_ARENA_BYTES 13056u
#define WHP_DOS_VDS_DDS_BYTES 16u
#define WHP_DOS_VDS_LOCK 0x8103u
#define WHP_DOS_VDS_UNLOCK 0x8104u
#define WHP_DOS_VDS_NO_BUFFER_REMAP 0x000cu
/* Qualitas VDS 1.1 private extension; never pass to generic VDS. */
#define WHP_DOS_MAX_VDS_BUS_PHYSICAL 0x0100u
#define WHP_DOS_MAX_VDS_VERSION 0x0101u
#define WHP_DOS_MAX_VDS_PRODUCT 0x4560u

enum whp_dos_nic_dma_state {
    WHP_DOS_DMA_EMPTY = 0,
    WHP_DOS_DMA_DIRECT,
    WHP_DOS_DMA_VDS_READY,
    WHP_DOS_DMA_VDS_HELD_INVALID,
    WHP_DOS_DMA_VDS_UNCERTAIN
};

enum whp_dos_nic_dma_result {
    WHP_DOS_DMA_OK = 0,
    WHP_DOS_DMA_BAD_ARGUMENT,
    WHP_DOS_DMA_BUSY,
    WHP_DOS_DMA_NO_MAPPING,
    WHP_DOS_DMA_BAD_MAPPING,
    WHP_DOS_DMA_UNCERTAIN,
    WHP_DOS_DMA_NOT_QUIESCED,
    WHP_DOS_DMA_UNLOCK_FAILED
};

/* The DOS platform must provide the actual resident, owned conventional
 * allocation and report its verified conventional-memory limit. Never use
 * arbitrary low-memory addresses or infer ownership from INT 12h alone.
 */
struct whp_dos_nic_block {
    uint16_t segment, offset, length;
    uint32_t conventional_end;
    int owned;
};

/* Implement INT 4Bh using a trusted, previously detected VDS provider.
 * Return 0 for CF clear, 1 for CF set, -1 for unknown transport outcome.
 * DDS is the exact little-endian 16-byte request/result, NOT a C far pointer.
 * The caller must serialize these operations and keep provider identity stable.
 */
typedef int (*whp_dos_vds_call)(void *context, uint16_t ax, uint16_t dx,
                                uint8_t dds[WHP_DOS_VDS_DDS_BYTES]);

struct whp_dos_nic_layout {
    uint32_t bus_base;
    uint16_t tx_ring, rx_ring, tx_buffers, rx_buffers, used;
};

struct whp_dos_nic_dma {
    enum whp_dos_nic_dma_state state;
    struct whp_dos_nic_layout layout;
    whp_dos_vds_call call;
    void *context;
    uint8_t dds[WHP_DOS_VDS_DDS_BYTES];
};

/* Zero-initialize once. No automatic direct fallback after VDS refusal.
 * The platform must also establish PCI bus == physical address translation;
 * VDS only guarantees a physical mapping. Lock success must be retained
 * until unlock, even if invalid.
 */
enum whp_dos_nic_dma_result whp_dos_nic_dma_claim_vds(
    struct whp_dos_nic_dma *dma, const struct whp_dos_nic_block *block,
    whp_dos_vds_call call, void *context, int provider_verified,
    int pci_dma_identity_verified);

/* Qualitas 386MAX 8.03 returns a CPU-physical address for ordinary VDS
 * calls outside INT 13h. The 1.1 extension instead requests bus-physical
 * translation. A VDS version or product number by itself is NOT proof
 * of provider identity. All evidence must refer to the live INT 4Bh
 * owner and the same resident block and NIC.
 */
struct whp_dos_max_vds_evidence {
    uint16_t version, product;
    int live_386max_provider_verified;
    int resident_after_manager;
    int stable_v86_mapping;
    int nic_bus_translation_verified;
};

enum whp_dos_nic_dma_result whp_dos_nic_dma_claim_386max(
    struct whp_dos_nic_dma *dma, const struct whp_dos_nic_block *block,
    whp_dos_vds_call call, void *context,
    const struct whp_dos_max_vds_evidence *evidence);

/* Only use for a separately verified bare real-mode physical identity
 * mapping, including PCI DMA translation, with no paging/remapping.
 * VDS absence is NOT such proof.
 */
enum whp_dos_nic_dma_result whp_dos_nic_dma_claim_direct(
    struct whp_dos_nic_dma *dma, const struct whp_dos_nic_block *block,
    int identity_verified);

/* Quiesced means independent proof NIC DMA stopped and IRQ callbacks drained.
 * Do not free the DOS block after a failed or uncertain unlock.
 */
enum whp_dos_nic_dma_result whp_dos_nic_dma_release(
    struct whp_dos_nic_dma *dma, int quiesced);
#endif
