/* WHP common section: read-only EDID 1.x base-block decoder for any display.
 * EDID identifies a display and possible timings; it does NOT identify
 * the physical DVI-I/DVI-D connector, prove TMDS availability, or select
 * any video mode. No DDC/I2C transactions or GPU register accesses.
 *
 * Reference: Linux DRM drm_edid.h (digital input and DTD field encoding).
 * https://gbmc.googlesource.com/linux/+/5e049663f678938dd56812ba870a471060f8ce28/include/drm/drm_edid.h
 */
#ifndef WHP_EDID_H
#define WHP_EDID_H

#include <stddef.h>
#include <stdint.h>

#define WHP_EDID_BASE_BYTES 128u

enum whp_edid_status {
    WHP_EDID_OK = 0,
    WHP_EDID_INVALID_ARGUMENT = -1,
    WHP_EDID_INVALID_LENGTH = -2,
    WHP_EDID_INVALID_HEADER = -3,
    WHP_EDID_INVALID_CHECKSUM = -4,
    WHP_EDID_UNSUPPORTED_VERSION = -5,
    WHP_EDID_INVALID_TIMING = -6
};

/* No platform-specific packing, pointers, or compiler pragmas in ABI data.
 * "first timing" is a candidate, not an approved framebuffer/video mode.
 */
struct whp_edid_base {
    unsigned char edid_version;
    unsigned char edid_revision;
    unsigned char digital_input;
    unsigned char advertised_extensions; /* NOT validated or decoded */
    unsigned char has_detailed_timing;
    unsigned char timing_descriptor_index; /* 0..3, only if present */
    unsigned short h_active;
    unsigned short v_active;
    unsigned short h_blanking;
    unsigned short v_blanking;
    uint32_t pixel_clock_khz; /* Up to 655,350: int is only 16 bits in Win16 */
};

/* Fails the build, not the display, if a compiler narrows the clock. */
typedef char whp_edid_clock_is_32_bits
    [sizeof(((struct whp_edid_base *)0)->pixel_clock_khz) == 4 ? 1 : -1];

/* Requires EXACTLY the 128-byte EDID 1.x base block, validated before
 * exposing metadata. On any failure *out is zeroed, if non-NULL.
 * A successful parse never means that DVI hardware is connected or usable.
 */
enum whp_edid_status
whp_edid_parse_base(const unsigned char *base, size_t length,
                    struct whp_edid_base *out);

#endif
