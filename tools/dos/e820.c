/* ACPI System Address Map Interfaces: INT 15h E820h. */
#include "e820.h"
#include <string.h>

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static uint64_t le64(const uint8_t *p)
{
    return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32;
}
struct interval { uint64_t base, end; };

enum whp_e820_status whp_e820_collect(int (*query)(struct whp_e820_reply *),
                                     struct whp_e820_summary *summary)
{
    struct interval ranges[WHP_E820_MAX];
    uint32_t tokens[WHP_E820_MAX];
    struct whp_e820_reply reply;
    struct whp_e820_summary result;
    uint64_t base, length, end;
    unsigned int n, i;
    memset(summary, 0, sizeof(*summary));
    memset(&result, 0, sizeof(result));
    memset(&reply, 0, sizeof(reply));

    for (n = 0; n < WHP_E820_MAX; ++n) {
        tokens[n] = reply.continuation;
        /* Same ES:DI buffer each call. Seed the optional valid bit. */
        memset(reply.bytes, 0, sizeof(reply.bytes));
        reply.bytes[20] = 1;
        reply.signature = 0;
        reply.size = 24;
        reply.flags = 1;
        if (!query(&reply))
            return n ? WHP_E820_INCOMPLETE : WHP_E820_UNAVAILABLE;
        if (reply.flags & 1u) {
            /* ACPI permits carry on the call after the last descriptor. */
            if (!n)
                return WHP_E820_UNAVAILABLE;
            break;
        }
        if (reply.signature != UINT32_C(0x534d4150) ||
            (reply.size != 20u && reply.size != 24u))
            return WHP_E820_INCOMPLETE;
        base = le64(reply.bytes);
        length = le64(reply.bytes + 8);
        if (length && (reply.size == 20u || (reply.bytes[20] & 1u))) {
            if (length > UINT64_MAX - base)
                return WHP_E820_INCOMPLETE;
            end = base + length;
            /* Do not double-count or resolve conflicting firmware ranges
             * by inventing a precedence rule. Adjacent ranges are fine. */
            for (i = 0; i < result.ranges; ++i)
                if (base < ranges[i].end && end > ranges[i].base)
                    return WHP_E820_INCOMPLETE;
            ranges[result.ranges].base = base;
            ranges[result.ranges++].end = end;
            if (end > result.highest_end)
                result.highest_end = end;
            if (le32(reply.bytes + 16) == 1u) {
                result.usable += length;
                if (end > UINT64_C(0x100000000))
                    result.above4g += end - (base > UINT64_C(0x100000000) ?
                                             base : UINT64_C(0x100000000));
            }
        }
        if (!reply.continuation)
            break;
        for (i = 0; i <= n; ++i)
            if (tokens[i] == reply.continuation)
                return WHP_E820_INCOMPLETE;
    }
    if (n == WHP_E820_MAX || !result.ranges)
        return WHP_E820_INCOMPLETE;
    *summary = result;
    return WHP_E820_COMPLETE;
}

static void bytes(FILE *stream, const char *name, uint64_t value)
{
    /* Avoid 16-bit printf narrowing and dependency on a 64-bit format. */
    fprintf(stream, "  %s: %08lX%08lXh bytes", name,
            (unsigned long)(value >> 32), (unsigned long)(uint32_t)value);
    if ((value >> 20) <= UINT32_MAX)
        fprintf(stream, " (%lu MiB)", (unsigned long)(value >> 20));
    fputc('\n', stream);
}

void whp_e820_report(FILE *stream)
{
    struct whp_e820_summary summary;
    enum whp_e820_status status = whp_e820_collect(whp_e820_query, &summary);
    if (status != WHP_E820_COMPLETE) {
        fputs(status == WHP_E820_UNAVAILABLE ?
              "  E820 unavailable; RAM total unknown.\n" :
              "  E820 incomplete or conflicting; RAM total unknown.\n", stream);
        return;
    }
    fprintf(stream, "  E820: %u firmware ranges\n", summary.ranges);
    bytes(stream, "Type 1 RAM", summary.usable);
    bytes(stream, "Type 1 above 4GiB", summary.above4g);
    bytes(stream, "Highest exclusive end", summary.highest_end);
    fputs("  Not installed DIMM capacity or DOS free RAM.\n", stream);
}
