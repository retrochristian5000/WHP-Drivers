/* ACPI 6.5 sections 5.2.5.1 and 5.2.5.3; portable bounded scanner. */
#include "acpi_scan.h"
#include <string.h>

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int read_bytes(whp_acpi_read_byte read, void *context,
                      uint32_t address, uint8_t *bytes, unsigned int count)
{
    unsigned int i;
    for (i = 0u; i < count; ++i)
        if (read(context, address + i, &bytes[i]) != 0)
            return 0;
    return 1;
}

static unsigned int sum_bytes(const uint8_t *bytes, unsigned int count)
{
    unsigned int i, sum = 0u;
    for (i = 0u; i < count; ++i)
        sum = (sum + bytes[i]) & 0xffu;
    return sum;
}

static void scan_window(whp_acpi_read_byte read, void *context,
                        uint32_t start, uint32_t end,
                        struct whp_acpi_scan *r)
{
    uint32_t address, length, offset;
    uint8_t bytes[36], extra;
    unsigned int sum;
    for (address = start; address + 8u <= end; address += 16u) {
        if (!read_bytes(read, context, address, bytes, 1u)) {
            r->unreadable = 1u;
            continue;
        }
        if (bytes[0] != 'R')
            continue;
        if (!read_bytes(read, context, address + 1u, bytes + 1, 7u)) {
            r->unreadable = 1u;
            continue;
        }
        if (memcmp(bytes, "RSD PTR ", 8u) != 0)
            continue;
        if (end - address < 20u) {
            ++r->rejected;
            continue;
        }
        if (!read_bytes(read, context, address + 8u, bytes + 8, 12u)) {
            r->unreadable = 1u;
            continue;
        }
        if (sum_bytes(bytes, 20u) != 0u || bytes[15] == 1u) {
            ++r->rejected;
            continue;
        }
        length = 20u;
        if (bytes[15] >= 2u) {
            if (end - address < 36u) {
                ++r->rejected;
                continue;
            }
            if (!read_bytes(read, context, address + 20u, bytes + 20, 16u)) {
                r->unreadable = 1u;
                continue;
            }
            length = le32(bytes + 20);
            /* Never follow an arbitrary length outside this window.
             * Future longer revisions can be checked without allocating. */
            if (length < 36u || length > 4096u || length > end - address) {
                ++r->rejected;
                continue;
            }
            sum = sum_bytes(bytes, 36u);
            for (offset = 36u; offset < length; ++offset) {
                if (read(context, address + offset, &extra) != 0)
                    break;
                sum = (sum + extra) & 0xffu;
            }
            if (offset != length) {
                r->unreadable = 1u;
                continue;
            }
            if (sum != 0u) {
                ++r->rejected;
                continue;
            }
        }
        r->found = 1u;
        r->address = address;
        r->length = length;
        r->revision = bytes[15];
        r->rsdt = le32(bytes + 16);
        if (r->revision >= 2u) {
            r->xsdt_low = le32(bytes + 24);
            r->xsdt_high = le32(bytes + 28);
        }
        return;
    }
}

void whp_acpi_scan_legacy(whp_acpi_read_byte read, void *context,
                          unsigned int ebda_segment,
                          unsigned int conventional_kb,
                          struct whp_acpi_scan *r)
{
    uint32_t ebda;
    if (!r)
        return;
    memset(r, 0, sizeof(*r));
    if (!read) {
        r->unreadable = 1u;
        return;
    }
    /* The BDA word can be unrelated on older PCs. Only admit a full
     * KiB above reported conventional RAM and below VGA memory. */
    ebda = (uint32_t)ebda_segment << 4;
    if (conventional_kb >= 64u && conventional_kb <= 640u &&
        ebda_segment <= 0x9fc0u &&
        ebda >= (uint32_t)conventional_kb * 1024u) {
        r->ebda_scanned = 1u;
        scan_window(read, context, ebda, ebda + 1024u, r);
    }
    if (!r->found)
        scan_window(read, context, 0xe0000UL, 0x100000UL, r);
}
