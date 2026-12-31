/* Decode VESA BIOS answers for the DOS probe. No BIOS calls are made here:
 * the DOS program supplies the bytes, and host tests supply synthetic ones.
 */
#ifndef WHP_DOS_VESA_REPORT_H
#define WHP_DOS_VESA_REPORT_H

#include <stddef.h>
#include <stdint.h>

#define WHP_VESA_CONTROLLER_BYTES 512u
#define WHP_VESA_MODE_BYTES 256u

struct whp_vesa_controller {
    uint16_t version;        /* 0x0300 is VBE 3.0 */
    uint16_t memory_64k;     /* video memory in 64 KiB units */
    uint32_t capabilities;
    uint16_t list_offset;    /* real-mode address of the mode list */
    uint16_t list_segment;
};

/* Things the Windows 98 SE display driver has to cope with. */
#define WHP_VESA_NOTE_NO_ADDRESS   0x01u /* linear, but no address given */
#define WHP_VESA_NOTE_LINE_DIFFERS 0x02u /* linear line length is different */
#define WHP_VESA_NOTE_COLORS       0x04u /* unusual color layout */
#define WHP_VESA_NOTE_TOO_BIG      0x08u /* larger than the video memory */

struct whp_vesa_mode {
    uint16_t number;
    uint16_t width;
    uint16_t height;
    uint16_t banked_line;
    uint16_t linear_line;    /* the length a linear mode really uses */
    uint8_t bpp;             /* 15 for 5:5:5 modes */
    uint8_t notes;
    uint32_t address;
};

/* Return 1 if the block is a valid VESA answer, else 0 with *out zeroed. */
int whp_vesa_read_controller(const uint8_t *block, size_t length,
                             struct whp_vesa_controller *out);

/* Return 1 if this is a supported color graphics mode with a linear
 * framebuffer, else 0 with *out zeroed. */
int whp_vesa_read_mode(const struct whp_vesa_controller *controller,
                       uint16_t number, const uint8_t *block, size_t length,
                       struct whp_vesa_mode *out);

#endif
