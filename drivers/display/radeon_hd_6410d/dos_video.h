/* Small-model MS-DOS display backend. Positions and lengths count pixels
 * except for the byte offset into the current VBE window. */
#ifndef WHP_R6410D_DOS_VIDEO_H
#define WHP_R6410D_DOS_VIDEO_H

#include <stddef.h>
#include <stdint.h>

#define WHP_DOS_WIDTH 640u
#define WHP_DOS_HEIGHT 480u

struct whp_dos_video {
    uint16_t mode, pitch, gran_kb, window_kb;
    uint16_t bank;
    int selected;
};

/* The bank callback must confirm success before the copy callback runs.
 * Both return nonzero on success. Only the driver may move window A. */
struct whp_dos_window {
    int (*select_bank)(void *ctx, uint16_t bank);
    int (*copy_pixels)(void *ctx, uint16_t offset,
                       const uint16_t *pixels, uint16_t count);
    void *ctx;
};

int whp_dos_video_mode(struct whp_dos_video *video, uint16_t number,
                       const uint8_t *info, size_t length, uint16_t memory_64k);
int whp_dos_video_span(struct whp_dos_video *video,
                       const struct whp_dos_window *io, uint16_t x, uint16_t y,
                       const uint16_t *pixels, uint16_t count);

#endif
