/* Simulate XMS replies independently of DOS vendor and BIOS answers. */
#include "xms.h"
#include <assert.h>
#include <string.h>

static int present, calls;
static uint16_t segment, offset, version, hma, a20, a20_error, wide_error;
static uint32_t largest, total;
static unsigned int requests[4];

int whp_xms_find(struct whp_xms *r)
{
    r->segment = segment;
    r->offset = offset;
    return present;
}

void whp_xms_call(struct whp_xms *r, unsigned int request)
{
    assert(r->segment == segment && r->offset == offset && calls < 4);
    requests[calls++] = request;
    r->bx = 0;
    switch (request) {
    case 0: r->ax = version; r->bx = 0x12ab; r->dx = hma; break;
    case 0x0700: r->ax = a20; r->bx = a20_error; break;
    case 0x0800: r->ax = 8192; r->dx = 13000; break;
    case 0x8800:
        assert(version >= 0x0300);
        r->ax = largest; r->dx = total; r->cx = 0x8fffffffUL;
        r->bx = wide_error;
        break;
    default: assert(0);
    }
}

static char output[512];

static void check(int count, const char *expected)
{
    FILE *f = tmpfile();
    size_t n;
    assert(f);
    calls = 0;
    whp_xms_report(f);
    rewind(f);
    n = fread(output, 1, sizeof(output) - 1, f);
    assert(feof(f) && !ferror(f));
    output[n] = 0;
    fclose(f);
    assert(calls == count && strstr(output, expected));
    if (calls) assert(requests[0] == 0);
    if (calls > 1) {
        assert(requests[1] == 0x0700);
        assert(requests[2] == (version >= 0x300 ? 0x8800u : 0x0800u));
    }
    if (calls == 4) assert(requests[3] == 0x0800);
}

int main(void)
{
    check(0, "not detected");
    present = 1;
    check(0, "unusable entry");
    segment = 0x0040;
    check(0, "unusable entry");
    segment = 0xb800;
    check(0, "unusable entry");
    segment = offset = 0xffff;
    check(0, "unusable entry");
    segment = 0x1800; offset = 0x0110;
    version = 0x02af;
    check(1, "unrecognized");
    version = 0x0235;
    check(3, "XMS 2.35, revision 12ABh, HMA absent, A20 disabled");
    assert(strstr(output, "08h (16-bit): 13000 KiB free, largest block 8192 KiB"));
    assert(!strstr(output, "highest address"));
    segment = 0xdc00; version = 0x0300; a20 = hma = 1;
    largest = 131072; total = 524288;
    check(3, "88h: 524288 KiB free, largest block 131072 KiB");
    assert(strstr(output, "HMA present, A20 enabled"));
    assert(strstr(output, "highest address: 8FFFFFFFh"));
    wide_error = a20_error = 0x80;
    check(4, "08h (16-bit): 13000 KiB free");
    assert(strstr(output, "A20 unknown") && !strstr(output, "highest address"));
    wide_error = 0x81;
    check(3, "free memory unknown (BL=81h)");
    assert(strstr(output, "highest address: 8FFFFFFFh"));
    wide_error = 0xa0; total = largest = 0;
    check(3, "no free blocks");
    assert(strstr(output, "highest address: 8FFFFFFFh"));
    wide_error = a20_error = 0; a20 = hma = 2; largest = 100;
    check(3, "inconsistent free block sizes");
    assert(strstr(output, "HMA unknown, A20 unknown"));
    total = 0xffffffffUL;
    check(3, "inconsistent free block sizes");
    puts("DOS XMS: manager detection, version, A20 and memory cases passed");
    return 0;
}
