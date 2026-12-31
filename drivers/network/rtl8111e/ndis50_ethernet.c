#include "ndis50_ethernet.h"
#include "rtl8111e.h"

static const uint32_t reference_oids[] = {
    WHP_OID_GEN_SUPPORTED_LIST, WHP_OID_GEN_CURRENT_PACKET_FILTER,
    WHP_OID_802_3_PERMANENT_ADDRESS, WHP_OID_802_3_CURRENT_ADDRESS,
    WHP_OID_802_3_MULTICAST_LIST, WHP_OID_802_3_MAXIMUM_LIST_SIZE
};

static struct whp_ndis50_oid_result result(
    enum whp_ndis50_oid_status status, size_t transferred, size_t needed)
{
    struct whp_ndis50_oid_result r = {status, transferred, needed};
    return r;
}

static void copy_bytes(uint8_t *dst, const uint8_t *src, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i)
        dst[i] = src[i];
}

static void copy_state(struct whp_ndis50_ethernet *dst,
                       const struct whp_ndis50_ethernet *src)
{
    size_t i;
    copy_bytes(dst->permanent, src->permanent, 6u);
    copy_bytes(dst->current, src->current, 6u);
    dst->filter = src->filter;
    dst->multicast_count = src->multicast_count;
    for (i = 0; i < WHP_NDIS50_MULTICAST_MAX; ++i)
        copy_bytes(dst->multicast[i], src->multicast[i], 6u);
}

static int equal_address(const uint8_t *a, const uint8_t *b)
{
    size_t i;
    for (i = 0; i < 6u; ++i)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static int broadcast(const uint8_t *a)
{
    static const uint8_t all[6] = {255,255,255,255,255,255};
    return equal_address(a, all);
}

static uint32_t get_u32(const uint8_t *b)
{
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
        ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

static void put_u32(uint8_t *b, uint32_t value)
{
    unsigned int i;
    for (i = 0; i < 4u; ++i)
        b[i] = (uint8_t)(value >> (8u * i));
}

static int valid_state(const struct whp_ndis50_ethernet *s)
{
    return s && whp_rtl8111e_mac_valid(s->permanent) &&
        whp_rtl8111e_mac_valid(s->current) &&
        s->multicast_count <= WHP_NDIS50_MULTICAST_MAX &&
        !(s->filter & ~WHP_NDIS_ETHERNET_FILTERS);
}

int whp_ndis50_ethernet_init(struct whp_ndis50_ethernet *s,
    const uint8_t permanent[6], const uint8_t current[6])
{
    struct whp_ndis50_ethernet fresh;
    size_t i, j;
    if (!s || !whp_rtl8111e_mac_valid(permanent) ||
        !whp_rtl8111e_mac_valid(current))
        return 0;
    copy_bytes(fresh.permanent, permanent, 6u);
    copy_bytes(fresh.current, current, 6u);
    fresh.filter = 0;
    fresh.multicast_count = 0;
    for (i = 0; i < WHP_NDIS50_MULTICAST_MAX; ++i)
        for (j = 0; j < 6u; ++j)
            fresh.multicast[i][j] = 0;
    copy_state(s, &fresh);
    return 1;
}

struct whp_ndis50_oid_result whp_ndis50_ethernet_query(
    const struct whp_ndis50_ethernet *s, uint32_t oid,
    uint8_t *buffer, size_t length)
{
    size_t n, i;
    if (!valid_state(s))
        return result(WHP_OID_INVALID_DATA, 0, 0);
    switch (oid) {
    case WHP_OID_GEN_SUPPORTED_LIST:
        n = sizeof(reference_oids);
        break;
    case WHP_OID_GEN_CURRENT_PACKET_FILTER:
    case WHP_OID_802_3_MAXIMUM_LIST_SIZE:
        n = 4u;
        break;
    case WHP_OID_802_3_PERMANENT_ADDRESS:
    case WHP_OID_802_3_CURRENT_ADDRESS:
        n = 6u;
        break;
    case WHP_OID_802_3_MULTICAST_LIST:
        n = 6u * s->multicast_count;
        break;
    default:
        return result(WHP_OID_NOT_SUPPORTED, 0, 0);
    }
    if (length < n)
        return result(WHP_OID_INVALID_LENGTH, 0, n);
    if (n && !buffer)
        return result(WHP_OID_INVALID_DATA, 0, 0);
    switch (oid) {
    case WHP_OID_GEN_SUPPORTED_LIST:
        for (i = 0; i < sizeof(reference_oids)/sizeof(reference_oids[0]); ++i)
            put_u32(buffer + 4u * i, reference_oids[i]);
        break;
    case WHP_OID_GEN_CURRENT_PACKET_FILTER:
        put_u32(buffer, s->filter);
        break;
    case WHP_OID_802_3_MAXIMUM_LIST_SIZE:
        put_u32(buffer, WHP_NDIS50_MULTICAST_MAX);
        break;
    case WHP_OID_802_3_PERMANENT_ADDRESS:
        copy_bytes(buffer, s->permanent, 6u);
        break;
    case WHP_OID_802_3_CURRENT_ADDRESS:
        copy_bytes(buffer, s->current, 6u);
        break;
    case WHP_OID_802_3_MULTICAST_LIST:
        for (i = 0; i < s->multicast_count; ++i)
            copy_bytes(buffer + 6u * i, s->multicast[i], 6u);
        break;
    }
    return result(WHP_OID_OK, n, 0);
}

struct whp_ndis50_oid_result whp_ndis50_ethernet_prepare_set(
    const struct whp_ndis50_ethernet *active, uint32_t oid,
    const uint8_t *buffer, size_t length,
    struct whp_ndis50_ethernet *candidate)
{
    struct whp_ndis50_ethernet next;
    size_t i, j;
    if (!valid_state(active) || !candidate || candidate == active)
        return result(WHP_OID_INVALID_DATA, 0, 0);
    if (oid == WHP_OID_GEN_CURRENT_PACKET_FILTER) {
        uint32_t filter;
        if (length != 4u)
            return result(WHP_OID_INVALID_LENGTH, 0, 4u);
        if (!buffer)
            return result(WHP_OID_INVALID_DATA, 0, 0);
        filter = get_u32(buffer);
        if (filter & ~WHP_NDIS_ETHERNET_FILTERS)
            return result(WHP_OID_NOT_SUPPORTED, 0, 0);
        copy_state(&next, active);
        next.filter = filter; /* Replacement, never OR with old bits. */
    } else if (oid == WHP_OID_802_3_MULTICAST_LIST) {
        if (length % 6u)
            return result(WHP_OID_INVALID_LENGTH, 0, 0);
        if (length / 6u > WHP_NDIS50_MULTICAST_MAX)
            return result(WHP_OID_MULTICAST_FULL, 0, 0);
        if (length && !buffer)
            return result(WHP_OID_INVALID_DATA, 0, 0);
        for (i = 0; i < length / 6u; ++i) {
            const uint8_t *a = buffer + 6u * i;
            if (!(a[0] & 1u) || broadcast(a))
                return result(WHP_OID_INVALID_DATA, 0, 0);
        }
        copy_state(&next, active);
        next.multicast_count = length / 6u;
        for (i = 0; i < next.multicast_count; ++i)
            copy_bytes(next.multicast[i], buffer + 6u*i, 6u);
        for (; i < WHP_NDIS50_MULTICAST_MAX; ++i)
            for (j = 0; j < 6u; ++j)
                next.multicast[i][j] = 0;
    } else {
        return result(WHP_OID_NOT_SUPPORTED, 0, 0);
    }
    copy_state(candidate, &next);
    return result(WHP_OID_OK, length, 0);
}

int whp_ndis50_ethernet_accepts(const struct whp_ndis50_ethernet *s,
    const uint8_t *frame, size_t length)
{
    size_t i;
    if (!valid_state(s) || !frame || length < 14u)
        return 0;
    if (s->filter & WHP_NDIS_PROMISCUOUS)
        return 1;
    if (broadcast(frame))
        return (s->filter & WHP_NDIS_BROADCAST) != 0;
    if (frame[0] & 1u) {
        if (s->filter & WHP_NDIS_ALL_MULTICAST)
            return 1;
        if (!(s->filter & WHP_NDIS_MULTICAST))
            return 0;
        for (i = 0; i < s->multicast_count; ++i)
            if (equal_address(frame, s->multicast[i]))
                return 1;
        return 0;
    }
    return (s->filter & WHP_NDIS_DIRECTED) &&
        equal_address(frame, s->current);
}
