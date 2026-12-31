/* Command ring for the Radeon HD 6410D 3D engine. Memory only: nothing here
 * touches a register. C89, for every compiler and OS in this repo.
 *
 * Use: r3d_ring_begin(), some r3d_ring_word() calls, then r3d_ring_end().
 * Any mistake marks the ring broken, and a broken ring stays refused.
 */
#ifndef WHP_R3D_RING_H
#define WHP_R3D_RING_H

#include <stdint.h>

#define R3D_RING_FETCH 16u /* the engine reads this many words at a time */

struct r3d_ring {
    volatile uint32_t *words;
    uint32_t count;     /* ring length in words, a power of two */
    uint32_t write;     /* next word to fill */
    uint32_t reserved;  /* words still allowed since r3d_ring_begin() */
    int broken;
};

/* Returns 1 if the ring is usable. */
int r3d_ring_init(struct r3d_ring *ring, volatile uint32_t *words, uint32_t count);

/* Reserve room, given the engine's own read position. Returns 1 on success;
 * a full ring returns 0 and is not an error. */
int r3d_ring_begin(struct r3d_ring *ring, uint32_t words, uint32_t engine_read);

void r3d_ring_word(struct r3d_ring *ring, uint32_t value);

/* Queue one write to a configuration register (byte offset). */
void r3d_ring_config_reg(struct r3d_ring *ring, uint32_t reg, uint32_t value);

/* Pad to a whole fetch. Returns 1 if r3d_ring.write may go to the engine. */
int r3d_ring_end(struct r3d_ring *ring);

#endif
