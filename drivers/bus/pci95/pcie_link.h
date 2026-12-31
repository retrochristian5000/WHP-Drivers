/* Shared read-only decoder for the standard PCIe Link register group.
 * PCI Express Capability: Link Capabilities +0Ch, Link Status +12h.
 */
#ifndef WHP_PCI95_PCIE_LINK_H
#define WHP_PCI95_PCIE_LINK_H

#include <stddef.h>
#include <stdint.h>
#include "../../../common/whp_bytes.h"

/* The caller establishes the capability chain; this checks the group itself.
 * DLL Link Active is meaningful only with Link Capabilities bit 20 set.
 */
static __inline int whp_pcie_link_decode(const uint8_t *cfg, size_t size,
                                         unsigned int at, uint16_t *status,
                                         uint8_t *dll_active_valid)
{
    unsigned int flags, type;
    if (at < 0x40u || at > 0xecu || (at & 3u) ||
        at + 0x14u > size || cfg[at] != 0x10u)
        return 0;
    flags = whp_le16(cfg + at + 2u);
    type = (flags >> 4) & 0x0fu;
    if (!(flags & 0x0fu) ||
        !(type == 0u || type == 1u || (type >= 4u && type <= 8u)))
        return 0;
    *status = whp_le16(cfg + at + 0x12u);
    *dll_active_valid = (uint8_t)
        ((whp_le32(cfg + at + 0x0cu) & UINT32_C(0x00100000)) != 0u);
    return 1;
}

#endif
