/* Banked RGB565 for a real-mode caller. No physical LFB mapping. */
#include "dos_video.h"
#include "../../../common/whp_bytes.h"
#include "../win9x/vesa_rules.h"

int whp_dos_video_mode(struct whp_dos_video *v, uint16_t number,
                       const uint8_t *m, size_t length, uint16_t memory_64k)
{
    static const struct whp_dos_video empty;
    uint16_t pitch, gran, window;

    if (!v)
        return 0;
    *v = empty;
    /* 4F01h: supported, extended info, color, graphics, banking available.
     * Require a movable, writable window A at the VGA aperture. */
    if (!m || length != 256u || number < 0x100u || number > 0x1ffu ||
        (whp_le16(m) & 0x005bu) != 0x001bu || (m[2] & 5u) != 5u ||
        whp_le16(m + 8) != 0xa000u)
        return 0;
    gran = whp_le16(m + 4);
    window = whp_le16(m + 6);
    pitch = whp_le16(m + 16);
    if (!gran || !window || window > 64u || window % gran ||
        (pitch & 1u) || pitch < WHP_DOS_WIDTH * 2u ||
        (uint32_t)pitch * WHP_DOS_HEIGHT > ((uint32_t)memory_64k << 16))
        return 0;
    /* VBE 3.0 linear pitch and masks are unrelated to banked drawing. */
    if (whp_le16(m + 18) != WHP_DOS_WIDTH ||
        whp_le16(m + 20) != WHP_DOS_HEIGHT ||
        m[24] != 1u || m[25] != 16u || m[27] != 6u ||
        m[31] != 5u || m[33] != 6u || m[35] != 5u || m[37] != 0u ||
        m[32] != 11u || !whp_vesa_colors_ok(16u, m[32], m[34], m[36]))
        return 0;

    v->mode = number;
    v->pitch = pitch;
    v->gran_kb = gran;
    v->window_kb = window;
    return 1;
}

int whp_dos_video_span(struct whp_dos_video *v,
                       const struct whp_dos_window *io, uint16_t x, uint16_t y,
                       const uint16_t *pixels, uint16_t count)
{
    uint32_t pos, window, gran;
    if (!v || !v->mode || !v->gran_kb || !v->window_kb ||
        v->window_kb > 64u || v->window_kb % v->gran_kb || (v->pitch & 1u) ||
        !io || !io->select_bank || !io->copy_pixels || !pixels ||
        !count || x >= WHP_DOS_WIDTH || count > WHP_DOS_WIDTH - x ||
        y >= WHP_DOS_HEIGHT)
        return 0;
    pos = (uint32_t)y * v->pitch + 2u * x;
    window = (uint32_t)v->window_kb << 10;
    gran = (uint32_t)v->gran_kb << 10;
    while (count) {
        uint32_t offset = pos % window;
        uint16_t bank = (uint16_t)((pos - offset) / gran);
        uint16_t room = (uint16_t)((window - offset) / 2u);
        uint16_t n = count < room ? count : room;

        if (!v->selected || v->bank != bank) {
            v->selected = 0;
            if (!io->select_bank(io->ctx, bank))
                return 0;
            v->bank = bank;
            v->selected = 1;
        }
        if (!io->copy_pixels(io->ctx, (uint16_t)offset, pixels, n))
            return 0;
        pixels += n;
        pos += 2u * n;
        count -= n;
    }
    return 1;
}
