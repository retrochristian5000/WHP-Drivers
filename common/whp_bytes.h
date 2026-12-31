/* WHP common section: byte readers.
 *
 * Shared by every OS and tool. No OS calls, port access or hardware writes.
 * Must compile as C89 with Clang, native cc, and 16/32-bit OpenWatcom;
 * __inline is the spelling all four accept.
 */
#ifndef WHP_BYTES_H
#define WHP_BYTES_H

#include <stdint.h>

static __inline uint16_t whp_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static __inline uint32_t whp_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Big-endian, as in AMD's firmware files. */
static __inline uint32_t whp_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

#endif
