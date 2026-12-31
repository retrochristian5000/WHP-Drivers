/* Host tests for the DOS VESA decoder. Synthetic BIOS answers only. */
#include <string.h>
#include "vesa_report.h"

static uint8_t info[WHP_VESA_CONTROLLER_BYTES];
static uint8_t mode[WHP_VESA_MODE_BYTES];

static void put16(uint8_t *p, unsigned int value)
{
    p[0] = (uint8_t)(value & 0xffu);
    p[1] = (uint8_t)(value >> 8);
}

static void fixture(unsigned int version)
{
    memset(info, 0, sizeof(info));
    memcpy(info, "VESA", 4);
    put16(info + 4, version);
    put16(info + 14, 0x0022u);
    put16(info + 16, 0xc000u);
    put16(info + 18, 256u);          /* 16 MiB */
    memset(mode, 0, sizeof(mode));
    put16(mode, 0x00bbu);
    put16(mode + 16, 7680u);
    put16(mode + 18, 1920u);
    put16(mode + 20, 1080u);
    mode[25] = 32u;
    mode[31] = 8u; mode[32] = 16u; mode[33] = 8u; mode[34] = 8u; mode[35] = 8u;
    put16(mode + 42, 0xd000u);       /* address D0000000h */
}

int main(void)
{
    struct whp_vesa_controller c;
    struct whp_vesa_mode m;

    fixture(0x0300u);
    if (!whp_vesa_read_controller(info, sizeof(info), &c) ||
        c.version != 0x0300u || c.memory_64k != 256u ||
        c.list_offset != 0x0022u || c.list_segment != 0xc000u)
        return 1;
    if (!whp_vesa_read_mode(&c, 0x0123u, mode, sizeof(mode), &m) ||
        m.width != 1920u || m.height != 1080u || m.bpp != 32u ||
        m.address != 0xd0000000UL || m.linear_line != 7680u || m.notes)
        return 2;

    put16(mode + 50, 8192u);         /* a different linear line length */
    if (!whp_vesa_read_mode(&c, 0x0123u, mode, sizeof(mode), &m) ||
        m.linear_line != 8192u || m.notes != WHP_VESA_NOTE_LINE_DIFFERS)
        return 3;
    c.version = 0x0200u;             /* that field does not exist in 2.0 */
    if (!whp_vesa_read_mode(&c, 0x0123u, mode, sizeof(mode), &m) ||
        m.linear_line != 7680u || m.notes)
        return 4;

    fixture(0x0200u);
    put16(mode + 42, 0u);
    if (!whp_vesa_read_mode(&c, 0x0123u, mode, sizeof(mode), &m) ||
        m.notes != WHP_VESA_NOTE_NO_ADDRESS)
        return 5;
    fixture(0x0200u);
    c.memory_64k = 64u;              /* 4 MiB is too little for 1080p */
    if (!whp_vesa_read_mode(&c, 0x0123u, mode, sizeof(mode), &m) ||
        m.notes != WHP_VESA_NOTE_TOO_BIG)
        return 6;
    c.memory_64k = 256u;
    mode[32] = 0u; mode[36] = 16u;   /* red and blue exchanged */
    if (!whp_vesa_read_mode(&c, 0x0123u, mode, sizeof(mode), &m) ||
        m.notes != WHP_VESA_NOTE_COLORS)
        return 7;
    fixture(0x0200u);
    mode[25] = 16u; mode[33] = 5u; mode[31] = 5u; mode[35] = 5u;
    mode[32] = 10u; mode[34] = 5u;
    put16(mode + 16, 3840u);
    if (!whp_vesa_read_mode(&c, 0x0123u, mode, sizeof(mode), &m) ||
        m.bpp != 15u || m.notes)
        return 8;

    put16(mode, 0x003bu);            /* no linear framebuffer */
    if (whp_vesa_read_mode(&c, 0x0123u, mode, sizeof(mode), &m) || m.width)
        return 9;
    info[0] = 'X';
    if (whp_vesa_read_controller(info, sizeof(info), &c) || c.version)
        return 10;
    fixture(0x0102u);                /* VBE 1.2 has no linear modes */
    if (!whp_vesa_read_controller(info, sizeof(info), &c) ||
        whp_vesa_read_mode(&c, 0x0123u, mode, sizeof(mode), &m))
        return 11;
    return whp_vesa_read_controller(info, 256u, &c) ? 12 : 0;
}
