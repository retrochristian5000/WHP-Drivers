/* Which video ports does this computer have, and how is each one wired?
 *
 * AMD's video BIOS holds a table with the answer. This reads that table from a
 * copy of the BIOS, such as the one at C0000h. It touches no register and
 * calls no BIOS code. The layout is the one Linux 6.12 reads for this chip
 * (radeon_atombios.c, atombios.h, ObjectID.h). C89; 16-bit compilers too.
 *
 * It says what the board maker built, not which monitor is plugged in.
 */
#ifndef WHP_ATOM_PORTS_H
#define WHP_ATOM_PORTS_H

#include <stdint.h>

#define WHP_ATOM_MAX_PORTS 8

typedef uint8_t (*whp_atom_read)(void *context, uint32_t offset);

enum whp_atom_result {
    WHP_ATOM_OK = 0,
    WHP_ATOM_DAMAGED,       /* a table points outside the BIOS */
    WHP_ATOM_NO_BIOS,       /* no video BIOS there at all */
    WHP_ATOM_NO_PORT_TABLE, /* an AMD BIOS, but without this table */
    WHP_ATOM_NOT_AMD,
    WHP_ATOM_TOO_MANY       /* more ways out than this can hold */
};

/* One way from the Radeon to a port. A DVI-I port can have two: one digital
 * and one analog. IDs are AMD's: type, number of its kind, and kind. */
struct whp_atom_port {
    uint16_t connector;
    uint16_t device;        /* one bit: AMD's name for this display */
    uint16_t output;        /* the part of the Radeon that sends the signal */
    uint16_t converter;     /* a chip on the way that changes it, or 0 */
    uint8_t plug;           /* plug-detect signal 1 to 6, or 0 */
    uint8_t has_ddc;
    uint8_t ddc;            /* line on which the monitor's data is read */
};

struct whp_atom_ports {
    uint16_t vendor, device; /* PCI ID the BIOS was made for, or 0 */
    unsigned count;
    struct whp_atom_port port[WHP_ATOM_MAX_PORTS];
};

/* "size" is how many bytes "read" can reach. The BIOS's own length is used if
 * it is smaller. On failure *out holds no port. */
enum whp_atom_result whp_atom_read_ports(whp_atom_read read, void *context,
                                         uint32_t size, struct whp_atom_ports *out);

/* Plain names; never 0. */
const char *whp_atom_connector_name(uint16_t connector);
const char *whp_atom_converter_name(uint16_t converter);
const char *whp_atom_output_name(uint16_t output);

int whp_atom_is_analog(const struct whp_atom_port *port);
int whp_atom_is_dvi(const struct whp_atom_port *port);

/* Fastest digital pixel clock this DVI variant may carry, in kHz, or 0 if the
 * way is not digital DVI. Faster modes must not be used, as in Linux's
 * radeon_dvi_mode_valid(). */
uint32_t whp_atom_dvi_limit_khz(const struct whp_atom_port *port);

#endif
