/* Host tests for the common section. Synthetic data only; no hardware. */
#include "whp_bytes.h"
#include "whp_edid.h"

/* One 1920x1080 at 60 Hz detailed timing: 148,500 kHz. The clock needs more
 * than 16 bits, which is where the earlier "unsigned int" field failed.
 */
static void fixture_1080p(unsigned char *edid)
{
    static const unsigned char timing[8] =
        {0x02u, 0x3au, 0x80u, 0x18u, 0x71u, 0x38u, 0x2du, 0x40u};
    unsigned int i, sum = 0;

    for (i = 0; i < WHP_EDID_BASE_BYTES; ++i)
        edid[i] = 0;
    for (i = 1; i < 7; ++i)
        edid[i] = 0xffu;
    edid[18] = 1u;
    edid[19] = 3u;
    edid[20] = 0x80u;
    for (i = 0; i < 8; ++i)
        edid[54 + i] = timing[i];
    for (i = 0; i < 127; ++i)
        sum += edid[i];
    edid[127] = (unsigned char)((0u - sum) & 0xffu);
}

int main(void)
{
    /* Odd offsets and high bits: no alignment or sign-extension reliance. */
    static const uint8_t raw[7] = {0x00u, 0x44u, 0x96u, 0xefu, 0xbeu, 0xadu, 0xdeu};
    unsigned char edid[WHP_EDID_BASE_BYTES];
    struct whp_edid_base out;

    if (whp_le16(raw + 1) != 0x9644u || whp_le16(raw + 5) != 0xdeadu)
        return 1;
    if (whp_le32(raw + 3) != 0xdeadbeefUL)
        return 2;

    fixture_1080p(edid);
    if (whp_edid_parse_base(edid, sizeof(edid), &out) != WHP_EDID_OK)
        return 3;
    if (out.pixel_clock_khz != 148500UL)
        return 4;
    if (out.h_active != 1920u || out.h_blanking != 280u ||
        out.v_active != 1080u || out.v_blanking != 45u)
        return 5;
    return 0;
}
