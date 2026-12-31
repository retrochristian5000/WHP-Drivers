#include "acpi_scan.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define EBDA 0x9fc00UL
#define ROM 0xe0000UL
static uint8_t memory[0x100000UL];
static unsigned long reads;
static uint32_t unavailable;
static int allow_ebda;

static int read_byte(void *context, uint32_t address, uint8_t *value)
{
    (void)context;
    assert((address >= ROM && address < sizeof(memory)) ||
           (allow_ebda && address >= EBDA && address < EBDA + 1024u));
    ++reads;
    if (address == unavailable)
        return -1;
    *value = memory[address];
    return 0;
}

static void set32(uint8_t *p, uint32_t value)
{
    unsigned int i;
    for (i = 0; i < 4u; ++i)
        p[i] = (uint8_t)(value >> (8u * i));
}

static void checksum(uint8_t *p, unsigned int length, unsigned int index)
{
    unsigned int i;
    p[index] = 0;
    for (i = 0; i < length; ++i)
        if (i != index)
            p[index] = (uint8_t)(p[index] - p[i]);
}

static void rsdp(uint32_t address, unsigned int revision, unsigned int length)
{
    uint8_t *p = memory + address;
    memset(p, 0, length);
    memcpy(p, "RSD PTR ", 8);
    memcpy(p + 9, "WHP123", 6);
    p[15] = (uint8_t)revision;
    set32(p + 16, 0x07401234UL);
    checksum(p, 20, 8);
    if (revision >= 2u) {
        set32(p + 20, length);
        set32(p + 24, 0x12345678UL);
        set32(p + 28, 0x1234UL);
        checksum(p, length, 32);
    }
}

static void reset(void)
{
    memset(memory, 0, sizeof(memory));
    reads = 0;
    unavailable = 0;
    allow_ebda = 1;
}

int main(void)
{
    struct whp_acpi_scan r;
    unsigned int i;
    reset();
    whp_acpi_scan_legacy(read_byte, 0, 0x9fc0u, 639u, &r);
    assert(!r.found && !r.rejected && r.ebda_scanned && !r.unreadable);
    assert(reads == 64u + 8192u);
    rsdp(ROM + 32u, 0, 20);
    rsdp(EBDA + 16u, 2, 36);
    whp_acpi_scan_legacy(read_byte, 0, 0x9fc0u, 639u, &r);
    assert(r.found && r.address == EBDA + 16u && r.revision == 2u);
    assert(r.rsdt == 0x07401234UL && r.xsdt_low == 0x12345678UL &&
           r.xsdt_high == 0x1234UL && r.length == 36u);

    /* Independently invalidate both checksums, retain BIOS fallback. */
    for (i = 0; i < 36u; ++i) {
        rsdp(EBDA + 16u, 2, 36);
        memory[EBDA + 16u + i] ^= 0x80u;
        whp_acpi_scan_legacy(read_byte, 0, 0x9fc0u, 639u, &r);
        assert(r.found && r.address == ROM + 32u && r.revision == 0u &&
               r.xsdt_high == 0u && r.xsdt_low == 0u && r.length == 20u);
    }

    reset();
    allow_ebda = 0;
    rsdp(ROM + 64u, 3, 48);
    whp_acpi_scan_legacy(read_byte, 0, 0x9fc1u, 639u, &r);
    assert(r.found && !r.ebda_scanned && r.address == ROM + 64u &&
           r.revision == 3u && r.length == 48u);
    unavailable = ROM + 64u + 47u;
    whp_acpi_scan_legacy(read_byte, 0, 0x9fc0u, 640u, &r);
    assert(!r.found && r.unreadable && !r.ebda_scanned);

    reset();
    rsdp(ROM + 1u, 0, 20); /* Unaligned signature is not searched. */
    rsdp(ROM + 32u, 2, 36);
    set32(memory + ROM + 32u + 20u, 0xffffffffUL);
    rsdp(ROM + 96u, 2, 36);
    set32(memory + ROM + 96u + 20u, 35u);
    memcpy(memory + 0xffff0UL, "RSD PTR ", 8);
    rsdp(EBDA + 992u, 2, 36); /* cross the EBDA scan end */
    whp_acpi_scan_legacy(read_byte, 0, 0x9fc0u, 639u, &r);
    assert(!r.found && r.rejected == 4u && !r.unreadable);
    whp_acpi_scan_legacy(0, 0, 0, 0, &r);
    assert(!r.found && r.unreadable);
    puts("ACPI legacy scan: EBDA precedence, ROM fallback, 36 byte mutations, lengths, alignment and inaccessible memory passed");
    return 0;
}
