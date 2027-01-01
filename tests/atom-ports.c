/* Port table reader against made-up video BIOSes, whole and damaged. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "atom_ports.h"
#include "atom-ports-fixture.h"

static uint8_t bios[FIXTURE_BYTES];
static uint32_t limit;
static long reads;
static int failures, checks;

static void check(int ok, const char *what)
{
    ++checks;
    if (!ok) { ++failures; printf("FAIL %s\n", what); }
}

static uint8_t read_bios(void *context, uint32_t at)
{
    (void)context;
    ++reads;
    if (at >= limit) { printf("FAIL read past the end at %lXh\n", (unsigned long)at); exit(1); }
    return bios[at];
}

static enum whp_atom_result run(uint32_t size, struct whp_atom_ports *out)
{
    limit = size;
    reads = 0;
    return whp_atom_read_ports(read_bios, 0, size, out);
}

static void board(void)
{
    struct whp_atom_ports p;
    build_board(bios);
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_OK && p.count == 2, "two ports");
    check(p.vendor == 0x1002 && p.device == 0x9644, "PCI ID in the BIOS");
    check(whp_atom_is_dvi(&p.port[0]) && !whp_atom_is_dvi(&p.port[1]), "which one is DVI");
    check(!whp_atom_is_analog(&p.port[0]) && !whp_atom_is_analog(&p.port[1]), "both leave as digital");
    check(!p.port[0].converter && p.port[1].converter == 0x2122, "only VGA is converted");
    check(p.port[0].plug == 1 && p.port[1].plug == 2, "plug-detect numbers");
    check(p.port[0].has_ddc && p.port[0].ddc == 0x92, "monitor data line");
    check(!strcmp(whp_atom_connector_name(p.port[0].connector), "DVI-D"), "DVI name");
    check(!strcmp(whp_atom_connector_name(p.port[1].connector), "VGA"), "VGA name");
    check(!strcmp(whp_atom_output_name(p.port[0].output), "digital output 0, link A"), "output name");
    check(whp_atom_dvi_limit_khz(&p.port[0]) == 165000, "single link limit");
    check(whp_atom_dvi_limit_khz(&p.port[1]) == 0, "VGA has no DVI limit");
    p.port[0].connector = 0x3104;
    check(whp_atom_dvi_limit_khz(&p.port[0]) == 330000, "dual link limit");
    p.port[0].connector = 0x3112;
    check(whp_atom_dvi_limit_khz(&p.port[0]) == 165000, "unclear variant gets the lower limit");
    check(strstr(whp_atom_converter_name(p.port[1].converter), "NUTMEG") != 0, "converter name");
    check(!strcmp(whp_atom_converter_name(0), "none"), "no converter");
}

/* One DVI-I socket, reached both ways. */
static void dvi_i(void)
{
    static const struct fixture_path paths[] = {
        {0x0001, 0x3102, 0x2115, 0}, {0x0008, 0x3102, 0x221E, 0}, {0x0100, 0x3102, 0x2116, 0}};
    static const struct fixture_connector one[] = {{0x3102, 0x90, 7, 28}};
    struct whp_atom_ports p;
    build(bios, paths, 3, one, 1, 0);
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_OK && p.count == 2, "DVI-I has two ways");
    check(whp_atom_is_analog(&p.port[0]) && !whp_atom_is_analog(&p.port[1]), "analog and digital");
    check(!whp_atom_dvi_limit_khz(&p.port[0]) && whp_atom_dvi_limit_khz(&p.port[1]) == 330000,
          "only the digital way has a DVI limit");
    check(p.port[0].plug == 6 && p.port[1].plug == 6, "same socket, same plug-detect");
    check(!strcmp(whp_atom_output_name(p.port[1].output), "digital output 0, link B"), "link B");
}

static void refusals(void)
{
    struct whp_atom_ports p;
    unsigned i;
    struct fixture_path many[9];
    build_board(bios);
    check(run(0x40, &p) == WHP_ATOM_NO_BIOS, "too short");
    bios[0] = 0; check(run(FIXTURE_BYTES, &p) == WHP_ATOM_NO_BIOS, "no BIOS mark");
    build_board(bios); bios[2] = 0;
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_NO_BIOS, "no length");
    build_board(bios); bios[0x31] = '8';
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_NOT_AMD && p.device == 0x9644 && !p.count, "other maker");
    build_board(bios); bios[ROM_TABLE + 4] = 'X';
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_NOT_AMD, "older AMD BIOS");
    build_board(bios); put16(bios, DATA_LIST + 4 + 2 * 22, 0);
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_NO_PORT_TABLE, "no port table");
    build_board(bios); bios[OBJECTS + 3] = 1;
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_NO_PORT_TABLE, "port table too old");
    build_board(bios); put16(bios, OBJECTS + 14, 0xFF00);
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_DAMAGED && !p.count, "paths outside");
    build_board(bios); put16(bios, OBJECTS + PATHS + 4 + 2, 0);
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_DAMAGED, "path without a length");
    build_board(bios); bios[2] = 1;
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_DAMAGED, "its own length is smaller");
    for (i = 0; i < 9; ++i) many[i] = board_paths[0];
    build(bios, many, 9, board_connectors, 2, 0);
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_TOO_MANY && !p.count, "too many paths");
    build(bios, many, 8, board_connectors, 2, 0);
    check(run(FIXTURE_BYTES, &p) == WHP_ATOM_OK && p.count == 8, "exactly enough room");
}

/* Any damage must end soon and stay inside: read_bios() stops the test if not. */
static void damage(void)
{
    struct whp_atom_ports p;
    uint32_t seed, i;
    long most = 0;
    for (seed = 1; seed <= 20000; ++seed) {
        build_random(bios, seed);
        fixture_state = seed * 7919u;
        for (i = 0; i < 1 + seed % 6; ++i) {
            static const uint16_t places[] = {0x02, 0x18, 0x48, ROM_TABLE + 0x20, DATA_LIST,
                PIN_LIST, OBJECTS, OBJECTS + CONNECTORS, OBJECTS + PATHS, OBJECTS + NOTES};
            put8(bios, places[pick(10)] + pick(64), pick(256));
        }
        run(seed % 3 ? FIXTURE_BYTES : 0x4A + pick(FIXTURE_BYTES - 0x4A), &p);
        if (reads > most) most = reads;
        if (p.count > WHP_ATOM_MAX_PORTS) break;
    }
    check(seed == 20001, "never more ports than room");
    check(most < 200000, "damaged tables end soon");
}

int main(int argc, char **argv)
{
    if (argc == 2) { /* write the example board, for a test under DOS */
        FILE *to = fopen(argv[1], "wb");
        unsigned i, sum = 0;
        build_board(bios);
        bios[3] = 0xCB; /* its start-up code: return at once */
        for (i = 0; i < FIXTURE_BYTES; ++i) sum += bios[i];
        bios[FIXTURE_BYTES - 1] = (uint8_t)(0 - sum); /* BIOSes add up to 0 */
        return !to || fwrite(bios, 1, sizeof(bios), to) != sizeof(bios) || fclose(to);
    }
    board();
    dvi_i();
    refusals();
    damage();
    printf("%s: video port table, %d checks, %d failed, 20000 damaged BIOSes\n",
           failures ? "FAIL" : "PASS", checks, failures);
    return failures != 0;
}
