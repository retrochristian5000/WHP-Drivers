#include "atom_ports.h"

/* Places in the BIOS, from Linux's atom.h. */
#define AT_LENGTH        2u     /* in 512-byte units */
#define AT_PCI_DATA      0x18u
#define AT_AMD_MARK      0x30u
#define AT_ROM_TABLE     0x48u
#define ROM_MARK         4u     /* inside the ROM table */
#define ROM_DATA_LIST    0x20u
#define DATA_PIN_LIST    12u    /* numbers in the list of data tables */
#define DATA_OBJECTS     22u

/* Object IDs: bits 0-7 kind, 8-10 which one, 12-14 type. */
#define TYPE(id)         (((id) >> 12) & 7u)
#define KIND(id)         ((id) & 0xFFu)
#define TYPE_ENCODER     2u
#define TYPE_CONNECTOR   3u
#define RECORD_DDC       1u
#define RECORD_PLUG      2u
#define LAST_RECORD_TYPE 21u
#define DEVICE_COMPONENT 0x0100u /* component video: Linux skips it too */
#define DEVICE_TV        0x0004u
#define PLUG_PINS        (0x64B4u / 4) /* register that holds the plug pins */

struct bios {
    whp_atom_read read;
    void *context;
    uint32_t size;
    int outside;                /* something pointed past the end */
};

static unsigned byte_at(struct bios *b, uint32_t at)
{
    if (at < b->size) return b->read(b->context, at);
    b->outside = 1;
    return 0;
}

static uint16_t word_at(struct bios *b, uint32_t at)
{
    unsigned low = byte_at(b, at);
    return (uint16_t)(low | (byte_at(b, at + 1) << 8));
}

static int text_at(struct bios *b, uint32_t at, const char *text)
{
    for (; *text; ++text, ++at)
        if (byte_at(b, at) != (unsigned char)*text) return 0;
    return 1;
}

/* Place of one data table, or 0. */
static uint32_t data_table(struct bios *b, unsigned number)
{
    uint32_t list = word_at(b, (uint32_t)word_at(b, AT_ROM_TABLE) + ROM_DATA_LIST);
    return word_at(b, list + 4 + 2 * number);
}

/* Which plug-detect signal is this pin? As radeon_atom_get_hpd_info_from_gpio()
 * for this chip family. */
static uint8_t plug_signal(struct bios *b, unsigned pin_id)
{
    static const uint8_t shifts[6] = {0, 8, 16, 24, 26, 28};
    uint32_t table = data_table(b, DATA_PIN_LIST), at, end;
    unsigned i;
    if (!table) return 0;
    end = table + word_at(b, table);
    for (at = table + 4; at + 4 <= end && !b->outside; at += 4) {
        if (byte_at(b, at + 3) != pin_id) continue;
        if (word_at(b, at) != PLUG_PINS) return 0;
        for (i = 0; i < 6; ++i)
            if (byte_at(b, at + 2) == shifts[i]) return (uint8_t)(i + 1);
        return 0;
    }
    return 0;
}

/* The connector's own notes: how to read its monitor, how to see a plug. */
static void connector_notes(struct bios *b, uint32_t header, struct whp_atom_port *port)
{
    uint32_t table = header + word_at(b, header + 6), at, note;
    unsigned count = byte_at(b, table), i;
    for (i = 0; i < count && !b->outside; ++i) {
        at = table + 4 + 8 * (uint32_t)i;
        if (word_at(b, at) != port->connector) continue;
        note = header + word_at(b, at + 4);
        while (!b->outside) {
            unsigned type = byte_at(b, note), length = byte_at(b, note + 1);
            if (!type || type > LAST_RECORD_TYPE || !length) return;
            if (type == RECORD_DDC) {
                port->has_ddc = 1;
                port->ddc = (uint8_t)byte_at(b, note + 2);
            } else if (type == RECORD_PLUG) {
                port->plug = plug_signal(b, byte_at(b, note + 2));
            }
            note += length;
        }
        return;
    }
}

static enum whp_atom_result read_paths(struct bios *b, uint32_t header,
                                       struct whp_atom_ports *out)
{
    uint16_t supported = word_at(b, header + 4);
    uint32_t path = header + word_at(b, header + 14);
    unsigned left = byte_at(b, path);
    for (path += 4; left && !b->outside; --left) {
        static const struct whp_atom_port empty;
        struct whp_atom_port port;
        unsigned length = word_at(b, path + 2), at;
        port = empty;
        port.device = word_at(b, path);
        port.connector = word_at(b, path + 4);
        if (length < 8) return WHP_ATOM_DAMAGED;
        for (at = 8; at + 2 <= length; at += 2) {
            uint16_t object = word_at(b, path + at);
            if (TYPE(object) != TYPE_ENCODER) continue;
            if (!port.output) port.output = object;
            else port.converter = object;
        }
        path += length;
        if (!(supported & port.device) || port.device == DEVICE_COMPONENT) continue;
        if (out->count == WHP_ATOM_MAX_PORTS) return WHP_ATOM_TOO_MANY;
        if (!(port.device & (DEVICE_TV | DEVICE_COMPONENT))) connector_notes(b, header, &port);
        out->port[out->count++] = port;
    }
    return WHP_ATOM_OK;
}

enum whp_atom_result whp_atom_read_ports(whp_atom_read read, void *context,
                                         uint32_t size, struct whp_atom_ports *out)
{
    static const struct whp_atom_ports empty;
    enum whp_atom_result result;
    struct bios b;
    uint32_t at;
    *out = empty;
    b.read = read;
    b.context = context;
    b.size = size;
    b.outside = 0;
    if (size < 0x4Au || word_at(&b, 0) != 0xAA55u || !byte_at(&b, AT_LENGTH))
        return WHP_ATOM_NO_BIOS;
    at = (uint32_t)byte_at(&b, AT_LENGTH) * 512u;
    if (at < size) b.size = at;
    at = word_at(&b, AT_PCI_DATA);
    if (text_at(&b, at, "PCIR")) {
        out->vendor = word_at(&b, at + 4);
        out->device = word_at(&b, at + 6);
    }
    if (!text_at(&b, AT_AMD_MARK, " 761295520") ||
        !text_at(&b, (uint32_t)word_at(&b, AT_ROM_TABLE) + ROM_MARK, "ATOM"))
        return WHP_ATOM_NOT_AMD;
    b.outside = 0;
    at = data_table(&b, DATA_OBJECTS);
    if (!at || byte_at(&b, at + 3) < 2)
        return b.outside ? WHP_ATOM_DAMAGED : WHP_ATOM_NO_PORT_TABLE;
    result = read_paths(&b, at, out);
    if (b.outside) result = WHP_ATOM_DAMAGED;
    if (result != WHP_ATOM_OK) out->count = 0;
    return result;
}

const char *whp_atom_connector_name(uint16_t connector)
{
    static const char *const names[] = {
        "none", "DVI-I", "DVI-I (dual link)", "DVI-D", "DVI-D (dual link)", "VGA",
        "composite TV", "S-Video", "component TV", "other", "TV", "SCART", "HDMI",
        "HDMI (type B)", "built-in panel", "TV", "PCIe slot", "CrossFire",
        "DVI (fixed)", "DisplayPort", "built-in panel (eDP)"
    };
    unsigned kind = KIND(connector);
    return TYPE(connector) == TYPE_CONNECTOR && kind < sizeof(names) / sizeof(names[0])
               ? names[kind] : "unknown";
}

/* The second of a pair of links shares its sender with the first. */
const char *whp_atom_output_name(uint16_t output)
{
    int second = ((output >> 8) & 7) == 2;
    if (TYPE(output) != TYPE_ENCODER) return "unknown";
    switch (KIND(output)) {
    case 0x04: case 0x15: return "analog output 1";
    case 0x05: case 0x16: return "analog output 2";
    case 0x1E: return second ? "digital output 0, link B" : "digital output 0, link A";
    case 0x20: return second ? "digital output 1, link B" : "digital output 1, link A";
    case 0x21: return second ? "digital output 2, link B" : "digital output 2, link A";
    case 0x25: return second ? "digital output 3, link B" : "digital output 3, link A";
    default: return "other output";
    }
}

const char *whp_atom_converter_name(uint16_t converter)
{
    if (!converter) return "none";
    if (TYPE(converter) != TYPE_ENCODER) return "unknown";
    if (KIND(converter) == 0x22) return "NUTMEG, DisplayPort to VGA";
    if (KIND(converter) == 0x23) return "TRAVIS, DisplayPort to VGA or panel";
    return "other chip";
}

int whp_atom_is_analog(const struct whp_atom_port *port)
{
    unsigned kind = KIND(port->output);
    return TYPE(port->output) == TYPE_ENCODER &&
           (kind == 0x04 || kind == 0x05 || kind == 0x15 || kind == 0x16);
}

int whp_atom_is_dvi(const struct whp_atom_port *port)
{
    unsigned kind = KIND(port->connector);
    return TYPE(port->connector) == TYPE_CONNECTOR &&
           ((kind >= 1 && kind <= 4) || kind == 0x12);
}

uint32_t whp_atom_dvi_limit_khz(const struct whp_atom_port *port)
{
    unsigned kind = KIND(port->connector);
    if (!whp_atom_is_dvi(port) || whp_atom_is_analog(port)) return 0;
    return kind == 2 || kind == 4 ? 330000uL : 165000uL;
}
