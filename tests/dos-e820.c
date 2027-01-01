#include "e820.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

struct range { uint64_t base, length; uint32_t type, attr; unsigned size; };
static struct range fixture[WHP_E820_MAX];
static unsigned int count, index, mode;
static void put(uint8_t *p, uint64_t v, unsigned int n)
{
    while (n--) { *p++ = (uint8_t)v; v >>= 8; }
}

int whp_e820_query(struct whp_e820_reply *r)
{
    static struct whp_e820_reply *buffer;
    struct range *e;
    if (!index)
        buffer = r;
    assert(r == buffer && r->bytes[20] == 1 && r->size == 24);
    assert(r->continuation == index);
    if (mode == 1)
        return 0;
    if (index == count) {
        r->flags = 1;
        return 1;
    }
    e = &fixture[index++];
    r->flags = 0;
    r->signature = (mode == 2 || (mode == 6 && index == 2)) ? 0 : UINT32_C(0x534d4150);
    r->size = e->size;
    r->continuation = mode == 3 && index == 2 ? 1 :
        (mode == 4 || mode == 5 || index < count ? index : 0);
    put(r->bytes, e->base, 8);
    put(r->bytes + 8, e->length, 8);
    put(r->bytes + 16, e->type, 4);
    if (e->size == 24)
        put(r->bytes + 20, e->attr, 4);
    return 1;
}
static void run(enum whp_e820_status expected, uint64_t total, uint64_t above)
{
    struct whp_e820_summary s;
    index = 0;
    assert(whp_e820_collect(whp_e820_query, &s) == expected);
    assert(s.usable == total && s.above4g == above);
}
int main(void)
{
    unsigned i;
    /* 3 GiB low + 5 GiB remapped high, reserved PCI hole. */
    fixture[0] = (struct range){0, 0xc0000000ULL, 1, 1, 20};
    fixture[1] = (struct range){0xc0000000ULL, 0x40000000ULL, 2, 1, 24};
    fixture[2] = (struct range){0x100000000ULL, 0x140000000ULL, 1, 1, 24};
    count = 3;
    run(WHP_E820_COMPLETE, 0x200000000ULL, 0x140000000ULL);
    /* Carry on the next call is a documented end-of-map convention. */
    mode = 4;
    run(WHP_E820_COMPLETE, 0x200000000ULL, 0x140000000ULL);
    mode = 0;
    fixture[2].attr = 0;
    run(WHP_E820_COMPLETE, 0xc0000000ULL, 0);
    fixture[2].attr = 1;
    fixture[2].base = 0xf0000000ULL;
    run(WHP_E820_INCOMPLETE, 0, 0);
    fixture[2].base = UINT64_MAX - 10;
    run(WHP_E820_INCOMPLETE, 0, 0);
    fixture[2].base = 0x100000000ULL;
    fixture[2].size = 19;
    run(WHP_E820_INCOMPLETE, 0, 0);
    fixture[2].size = 25;
    run(WHP_E820_INCOMPLETE, 0, 0);
    fixture[2].size = 24;
    mode = 1; run(WHP_E820_UNAVAILABLE, 0, 0);
    mode = 2; run(WHP_E820_INCOMPLETE, 0, 0);
    mode = 6; run(WHP_E820_INCOMPLETE, 0, 0);
    mode = 0; count = 0; run(WHP_E820_UNAVAILABLE, 0, 0);
    count = 3; mode = 3; run(WHP_E820_INCOMPLETE, 0, 0);

    /* One range straddles 4 GiB; above-4GiB is not the range's full size. */
    count = 1; mode = 0;
    fixture[0] = (struct range){0xf0000000ULL, 0x20000000ULL, 1, 1, 24};
    run(WHP_E820_COMPLETE, 0x20000000ULL, 0x10000000ULL);
    fixture[0].length = 0;
    run(WHP_E820_INCOMPLETE, 0, 0);
    fixture[0] = (struct range){0, 0x100000000ULL, 1, 1, 20};
    run(WHP_E820_COMPLETE, 0x100000000ULL, 0);
    for (i = 0; i < WHP_E820_MAX; ++i)
        fixture[i] = (struct range){(uint64_t)i * 0x100000000ULL,
                                    0x100000000ULL, 1, 1, 24};
    count = WHP_E820_MAX;
    run(WHP_E820_COMPLETE, (uint64_t)count << 32, (uint64_t)(count-1) << 32);
    mode = 5; run(WHP_E820_INCOMPLETE, 0, 0);
    mode = 0;
    {
        FILE *out = tmpfile();
        char buf[512]; size_t n;
        assert(out);
        index = 0;
        whp_e820_report(out);
        rewind(out);
        n = fread(buf, 1, sizeof(buf)-1, out);
        buf[n] = 0;
        assert(strstr(buf, "0000008000000000h bytes (524288 MiB)"));
        assert(strstr(buf, "0000007F00000000h bytes (520192 MiB)"));
        fclose(out);
    }
    puts("DOS E820: 18 64-bit map, transport-response and report cases passed");
    return 0;
}
