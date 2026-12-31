#include "vesa_report.h"
#include "../../common/whp_bytes.h"
#include "../../drivers/display/win9x/vesa_rules.h"

int whp_vesa_read_controller(const uint8_t *block, size_t length,
                             struct whp_vesa_controller *out)
{
    static const struct whp_vesa_controller empty;

    if (!out)
        return 0;
    *out = empty;
    if (!block || length != WHP_VESA_CONTROLLER_BYTES || block[0] != 'V' ||
        block[1] != 'E' || block[2] != 'S' || block[3] != 'A')
        return 0;
    out->version = whp_le16(block + 4);
    out->capabilities = whp_le32(block + 10);
    out->list_offset = whp_le16(block + 14);
    out->list_segment = whp_le16(block + 16);
    out->memory_64k = whp_le16(block + 18);
    return 1;
}

int whp_vesa_read_mode(const struct whp_vesa_controller *controller,
                       uint16_t number, const uint8_t *block, size_t length,
                       struct whp_vesa_mode *out)
{
    static const struct whp_vesa_mode empty;
    const uint8_t *colors;
    uint32_t memory;

    if (!out)
        return 0;
    *out = empty;
    /* Supported, color, graphics and linear framebuffer. */
    if (!controller || !block || length != WHP_VESA_MODE_BYTES ||
        controller->version < 0x0200u || (whp_le16(block) & 0x0099u) != 0x0099u)
        return 0;
    out->number = number;
    out->banked_line = whp_le16(block + 16);
    out->width = whp_le16(block + 18);
    out->height = whp_le16(block + 20);
    out->bpp = block[25];
    out->address = whp_le32(block + 40);
    out->linear_line = (uint16_t)whp_vesa_line_bytes(controller->version,
        out->banked_line, whp_le16(block + 50));

    /* Red, green and blue sizes and positions; VBE 3.0 has a linear set. */
    colors = block + 31;
    if (controller->version >= 0x0300u && block[54])
        colors = block + 54;
    if (out->bpp == 16 && colors[2] == 5)
        out->bpp = 15;
    if (!whp_vesa_colors_ok(out->bpp, colors[1], colors[3], colors[5]))
        out->notes |= WHP_VESA_NOTE_COLORS;
    if (out->linear_line != out->banked_line)
        out->notes |= WHP_VESA_NOTE_LINE_DIFFERS;
    memory = (uint32_t)controller->memory_64k << 16;
    if (!out->address)
        out->notes |= WHP_VESA_NOTE_NO_ADDRESS;
    else if (!whp_vesa_mode_fits(out->width, out->height, out->bpp,
                                 out->linear_line, out->address, out->address,
                                 memory))
        out->notes |= WHP_VESA_NOTE_TOO_BIG;
    return 1;
}
