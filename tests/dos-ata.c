#include "ata_probe.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fixture {
    unsigned mode, command, writes, data, ack, selected, packet;
    uint8_t initial;
};
static uint8_t read8(void *ctx, uint16_t port)
{
    struct fixture *f = ctx;
    if (port == 0x3f6u) {
        if (!f->selected)
            return f->initial;
        if (!f->command)
            return 0x40;
        if (f->mode == 2)
            return 0x80;
        if (f->mode == 3)
            return 0x41;
        if (f->mode == 4 && f->command == 0xec)
            return 0x41;
        return f->data == 256 ? 0x40 : 0x48;
    }
    if (port == 0x1f6u)
        return 0xa0;
    if (port == 0x1f7u) {
        ++f->ack;
        return 0x40;
    }
    if (port == 0x1f1u)
        return 4;
    if (port == 0x1f4u)
        return f->packet || (f->mode == 4 && f->command) ? 0x14 : 0;
    if (port == 0x1f5u)
        return f->packet || (f->mode == 4 && f->command) ? 0xeb : 0;
    assert(0);
    return 0xff;
}
static uint16_t read16(void *ctx, uint16_t port)
{
    struct fixture *f = ctx;
    assert(port == 0x1f0 && f->data < 256 && f->command);
    return f->data++;
}
static void write8(void *ctx, uint16_t port, uint8_t value)
{
    struct fixture *f = ctx;
    ++f->writes;
    if (port == 0x1f6u) {
        assert(value == 0xb0 || value == 0xa0);
        f->selected = value == 0xb0;
        return;
    }
    assert(port == 0x1f7u && (value == 0xec || value == 0xa1));
    f->command = value;
}
static void probe(unsigned mode, uint8_t initial, unsigned packet,
                  enum whp_ata_result expected, unsigned writes, unsigned data)
{
    struct fixture f = {0};
    struct whp_ata_io io = {&f, read8, read16, write8};
    uint16_t words[256];
    f.mode = mode; f.initial = initial; f.packet = packet;
    assert(whp_ata_identify(&io, 0x1f0, 0x3f6, 1, words) == expected);
    assert(f.writes == writes && f.data == data);
    assert(f.ack == (writes >= 3));
    if (expected == WHP_ATA_DISK || expected == WHP_ATA_PACKET)
        assert(words[255] == 255 && !f.selected);
    assert(whp_ata_identify(&io, 0x1f0, 0x376, 1, words) == WHP_ATA_UNAVAILABLE);
    assert(f.writes == writes);
}
static void report(uint16_t words[256], enum whp_ata_result type,
                   int expected, const char *wanted, const char *excluded)
{
    FILE *out = tmpfile();
    char buf[1024]; size_t n;
    assert(out && whp_ata_report(out, words, type) == expected);
    rewind(out); n = fread(buf, 1, sizeof(buf) - 1, out); buf[n] = 0;
    assert(strstr(buf, wanted));
    if (excluded)
        assert(!strstr(buf, excluded));
    fclose(out);
}
int main(void)
{
    uint16_t words[256] = {0};
    unsigned int i;
    FILE *input, *output;
    probe(0, 0x40, 0, WHP_ATA_DISK, 3, 256);
    probe(0, 0x40, 1, WHP_ATA_PACKET, 3, 256);
    probe(4, 0x40, 0, WHP_ATA_PACKET, 4, 256);
    probe(2, 0x40, 0, WHP_ATA_TIMEOUT, 2, 0);
    probe(3, 0x40, 0, WHP_ATA_ERROR, 3, 0);
    probe(0, 0xff, 0, WHP_ATA_UNAVAILABLE, 0, 0);
    probe(0, 0, 0, WHP_ATA_UNAVAILABLE, 0, 0);
    probe(0, 0x80, 0, WHP_ATA_BUSY, 0, 0);
    probe(0, 0x48, 0, WHP_ATA_BUSY, 0, 0);

    report(words, WHP_ATA_UNAVAILABLE, 0, "Invalid", "Advertised");
    memset(words, 0xff, sizeof(words));
    report(words, WHP_ATA_UNAVAILABLE, 0, "Invalid", "Advertised");
    memset(words, 0, sizeof(words));
    words[0] = 0x0040; words[80] = 0x0010; words[81] = 0x000e;
    report(words, WHP_ATA_DISK, 1, "ATA/ATAPI-4", "ATA/ATAPI-5");
    words[0] = 0x8580;
    report(words, WHP_ATA_PACKET, 1, "peripheral type=05h", "ATA/ATAPI-5");
    report(words, WHP_ATA_DISK, 0, "disagreement", "Advertised");
    words[0] = 0x848a;
    report(words, WHP_ATA_DISK, 1, "ATA IDENTIFY", "ATAPI IDENTIFY");
    words[0] = 0x40; words[80] = 0xffff;
    report(words, WHP_ATA_DISK, 1, "not reported", "Advertised");
    words[80] = 0; words[81] = 0;
    report(words, WHP_ATA_DISK, 1, "not reported", "Advertised");
    words[80] = 0x1000;
    report(words, WHP_ATA_DISK, 1, "ACS-5", "ACS-4");
    words[80] = 0x2000;
    report(words, WHP_ATA_DISK, 1, "reserved bits", "Advertised");
    words[222] = 0x103f;
    report(words, WHP_ATA_DISK, 1, "serial ATA", "parallel ATA");
    words[222] = 1;
    report(words, WHP_ATA_DISK, 1, "parallel ATA", "serial ATA");
    words[222] = 0xffff;
    report(words, WHP_ATA_DISK, 1, "Transport revision not reported", "serial ATA");
    words[80] = 0x0090;
    report(words, WHP_ATA_DISK, 1, "ATA/ATAPI-7", "ATA/ATAPI-6");
    words[255] = 0x00a5;
    report(words, WHP_ATA_DISK, 0, "corrupt", "Advertised");
    {
        unsigned sum = 0;
        for (i = 0; i < 256; ++i)
            sum += (words[i] & 0xffu) + (words[i] >> 8);
        words[255] |= (uint16_t)((0u - sum) & 0xffu) << 8;
    }
    report(words, WHP_ATA_DISK, 1, "ATA/ATAPI-7", "corrupt");
    input = tmpfile(); output = tmpfile();
    assert(input && output);
    for (i = 0; i < 256; ++i) {
        fputc(words[i] & 0xff, input); fputc(words[i] >> 8, input);
    }
    rewind(input); assert(!whp_ata_file(input, output));
    fputc(0, input); rewind(input); assert(whp_ata_file(input, output));
    fclose(input); fclose(output);
    puts("DOS ATA: 27 simulated IDENTIFY protocol, revision and file checks passed");
    return 0;
}
