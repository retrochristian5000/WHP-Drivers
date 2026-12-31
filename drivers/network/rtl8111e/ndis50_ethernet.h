/* NDIS 5-era Ethernet addressing/filter reference model.
 * No NDIS headers, callback ABI, MMIO, packet buffers or live binding.
 * Serialize with the shared miniport core. Values are public OID/filter
 * constants, not reconstructed historical DDK structs or status numbers.
 */
#ifndef WHP_RTL8111E_NDIS50_ETHERNET_H
#define WHP_RTL8111E_NDIS50_ETHERNET_H
#include <stddef.h>
#include <stdint.h>

#define WHP_OID_GEN_SUPPORTED_LIST          0x00010101u
#define WHP_OID_GEN_CURRENT_PACKET_FILTER   0x0001010eu
#define WHP_OID_802_3_PERMANENT_ADDRESS      0x01010101u
#define WHP_OID_802_3_CURRENT_ADDRESS        0x01010102u
#define WHP_OID_802_3_MULTICAST_LIST         0x01010103u
#define WHP_OID_802_3_MAXIMUM_LIST_SIZE      0x01010104u

#define WHP_NDIS_DIRECTED       0x00000001u
#define WHP_NDIS_MULTICAST      0x00000002u
#define WHP_NDIS_ALL_MULTICAST  0x00000004u
#define WHP_NDIS_BROADCAST      0x00000008u
#define WHP_NDIS_PROMISCUOUS    0x00000020u
#define WHP_NDIS_ETHERNET_FILTERS (WHP_NDIS_DIRECTED | WHP_NDIS_MULTICAST | \
    WHP_NDIS_ALL_MULTICAST | WHP_NDIS_BROADCAST | WHP_NDIS_PROMISCUOUS)

/* Bounded reference storage, not a claim about hardware filter capacity. */
#define WHP_NDIS50_MULTICAST_MAX 32u

struct whp_ndis50_ethernet {
    uint8_t permanent[6];
    uint8_t current[6];
    uint32_t filter;
    size_t multicast_count;
    uint8_t multicast[WHP_NDIS50_MULTICAST_MAX][6];
};

enum whp_ndis50_oid_status {
    WHP_OID_OK = 0,
    WHP_OID_INVALID_LENGTH,
    WHP_OID_INVALID_DATA,
    WHP_OID_NOT_SUPPORTED,
    WHP_OID_MULTICAST_FULL
};

struct whp_ndis50_oid_result {
    enum whp_ndis50_oid_status status;
    size_t transferred;
    size_t needed;
};

/* Both addresses must be independently supplied, valid unicast MACs.
 * Initializes filter and multicast list empty, as required for start.
 * Failure leaves output untouched.
 */
int whp_ndis50_ethernet_init(struct whp_ndis50_ethernet *state,
    const uint8_t permanent[6], const uint8_t current[6]);

/* Query the implemented *reference subset*, not an installable miniport
 * supported-OID list. Numeric fields use Win32 little-endian byte layout;
 * short buffers are unchanged and receive an exact needed size.
 * Query buffers must not overlap the state storage.
 */
struct whp_ndis50_oid_result whp_ndis50_ethernet_query(
    const struct whp_ndis50_ethernet *state, uint32_t oid,
    uint8_t *buffer, size_t length);

/* Prepare a complete candidate in separate storage. On success, a real
 * platform must program/verify hardware and only then commit candidate
 * to active state and complete the NDIS set. Do not alias active/candidate.
 * An unsuccessful set never changes active or candidate state.
 * Variable-list length errors have no unique needed size; needed is zero.
 * Project status values require translation by the verified DDK adapter.
 */
struct whp_ndis50_oid_result whp_ndis50_ethernet_prepare_set(
    const struct whp_ndis50_ethernet *active, uint32_t oid,
    const uint8_t *buffer, size_t length,
    struct whp_ndis50_ethernet *candidate);

/* Reference destination check for a validated complete Ethernet frame.
 * A future RX path must run this AFTER DMA ownership and length checks,
 * before indication. Exact multicast check rejects hash collisions.
 */
int whp_ndis50_ethernet_accepts(const struct whp_ndis50_ethernet *state,
    const uint8_t *frame, size_t length);
#endif
