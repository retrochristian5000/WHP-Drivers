/* Made-up AMD video BIOSes for the port tests. Nothing here comes from a real
 * one. "random" varies the layout; 0 gives the plain board below. */
#ifndef ATOM_PORTS_FIXTURE_H
#define ATOM_PORTS_FIXTURE_H

#include <stdint.h>
#include <string.h>

#define FIXTURE_BYTES 4096u
#define ROM_TABLE  0x0100u
#define DATA_LIST  0x0180u
#define PIN_LIST   0x0200u
#define OBJECTS    0x0300u
#define CONNECTORS 0x0020u /* from here on, relative to OBJECTS */
#define ENCODERS   0x0100u
#define PATHS      0x0180u
#define NOTES      0x0300u

struct fixture_path { uint16_t device, connector, output, converter; };
struct fixture_connector { uint16_t id; uint8_t ddc, pin, lut_shift; };

static void put8(uint8_t *bios, uint32_t at, unsigned value) { bios[at] = (uint8_t)value; }
static void put16(uint8_t *bios, uint32_t at, unsigned value)
{
    put8(bios, at, value & 255);
    put8(bios, at + 1, value >> 8);
}

static uint32_t fixture_state;
static uint32_t pick(uint32_t below)
{
    fixture_state = fixture_state * 1103515245u + 12345u;
    return (fixture_state >> 16) % below;
}

static void build(uint8_t *bios, const struct fixture_path *paths, unsigned path_count,
                  const struct fixture_connector *connectors, unsigned connector_count,
                  uint32_t random)
{
    uint32_t at, note;
    unsigned i;
    fixture_state = random;
    memset(bios, 0, FIXTURE_BYTES);
    put16(bios, 0, 0xAA55);
    put8(bios, 2, FIXTURE_BYTES / 512);
    put16(bios, 0x18, 0x0080);
    memcpy(bios + 0x80, "PCIR\x02\x10\x44\x96", 8);
    memcpy(bios + 0x30, " 761295520", 10);
    put16(bios, 0x48, ROM_TABLE);
    memcpy(bios + ROM_TABLE + 4, "ATOM", 4);
    put16(bios, ROM_TABLE + 0x20, DATA_LIST);
    put16(bios, DATA_LIST + 4 + 2 * 12, PIN_LIST);
    put16(bios, DATA_LIST + 4 + 2 * 22, OBJECTS);

    put16(bios, PIN_LIST, 4 + 4 * connector_count);
    for (i = 0; i < connector_count; ++i) {
        /* Now and then a pin that is not a plug signal at all. */
        put16(bios, PIN_LIST + 4 + 4 * i, random && !pick(6) ? 0x1234 : 0x64B4 / 4);
        put8(bios, PIN_LIST + 6 + 4 * i, connectors[i].lut_shift);
        put8(bios, PIN_LIST + 7 + 4 * i, connectors[i].pin);
    }

    put16(bios, OBJECTS, 16);
    put8(bios, OBJECTS + 2, 1);
    put8(bios, OBJECTS + 3, 3);
    put16(bios, OBJECTS + 4, random ? pick(65536) | 0x88 : 0xFFFF); /* supported */
    put16(bios, OBJECTS + 6, CONNECTORS);
    put16(bios, OBJECTS + 10, ENCODERS);
    put16(bios, OBJECTS + 14, PATHS);

    put8(bios, OBJECTS + CONNECTORS, connector_count);
    note = NOTES;
    for (i = 0; i < connector_count; ++i) {
        unsigned order = random ? pick(4) : 0;
        put16(bios, OBJECTS + CONNECTORS + 4 + 8 * i, connectors[i].id);
        put16(bios, OBJECTS + CONNECTORS + 8 + 8 * i, note);
        at = OBJECTS + note;
        if (order & 1) { put8(bios, at, 4); put8(bios, at + 1, 6); at += 6; }
        if (order != 2) {
            put8(bios, at, 1); put8(bios, at + 1, 4);
            put8(bios, at + 2, connectors[i].ddc); at += 4;
        }
        if (order == 3) { put8(bios, at, 21); put8(bios, at + 1, 5); at += 5; }
        put8(bios, at, 2); put8(bios, at + 1, 4);
        put8(bios, at + 2, connectors[i].pin); put8(bios, at + 3, 1); at += 4;
        if (random && !pick(3)) { put8(bios, at, 22); put8(bios, at + 1, 4); } /* ends it */
        note = at + 8 - OBJECTS;
    }

    put8(bios, OBJECTS + PATHS, path_count);
    at = OBJECTS + PATHS + 4;
    for (i = 0; i < path_count; ++i) {
        unsigned length = 8 + 2 + (paths[i].converter ? 2 : 0) + 2 * (random ? pick(3) : 0);
        put16(bios, at, paths[i].device);
        put16(bios, at + 2, length);
        put16(bios, at + 4, paths[i].connector);
        put16(bios, at + 6, 0x1100);
        put16(bios, at + 8, paths[i].output);
        if (paths[i].converter) put16(bios, at + 10, paths[i].converter);
        at += length;
    }
}

/* What we expect of the HP: DVI straight from the Radeon, VGA converted. The
 * socket was seen to be DVI-D. The rest is a guess to test with, NOT a reading
 * of the real board. */
static const struct fixture_path board_paths[] = {
    {0x0008, 0x3103, 0x211E, 0},            /* DVI-D, digital output 0 link A */
    {0x0001, 0x3105, 0x2121, 0x2122}        /* VGA, output 2, NUTMEG */
};
static const struct fixture_connector board_connectors[] = {
    {0x3103, 0x92, 0x21, 0},                /* plug-detect 1 */
    {0x3105, 0x93, 0x22, 8}                 /* plug-detect 2 */
};

static void build_board(uint8_t *bios)
{
    build(bios, board_paths, 2, board_connectors, 2, 0);
}

static void build_random(uint8_t *bios, uint32_t seed)
{
    static const uint8_t shifts[] = {0, 8, 16, 24, 26, 28, 4, 9};
    static const uint8_t outputs[] = {0x04, 0x05, 0x15, 0x16, 0x1E, 0x20, 0x21, 0x25};
    struct fixture_connector connectors[5];
    struct fixture_path paths[7];
    unsigned c, p, i;
    fixture_state = seed;
    c = 1 + pick(5);
    p = 1 + pick(7);
    for (i = 0; i < c; ++i) {
        connectors[i].id = (uint16_t)(0x3100 + 0x100 * i + pick(21));
        connectors[i].ddc = (uint8_t)(1 + pick(255));
        connectors[i].pin = (uint8_t)(1 + pick(40));
        connectors[i].lut_shift = shifts[pick(8)];
    }
    for (i = 0; i < p; ++i) {
        paths[i].device = (uint16_t)(1u << pick(12));
        paths[i].connector = connectors[pick(c)].id;
        paths[i].output = (uint16_t)(0x2100 + 0x100 * pick(2) + outputs[pick(8)]);
        paths[i].converter = (uint16_t)(pick(3) ? 0 : 0x2122 + pick(2));
    }
    build(bios, paths, p, connectors, c, seed | 1);
}

#endif
