#include "r3d_ring.h"
#include "r3d_regs.h"

int r3d_ring_init(struct r3d_ring *ring, volatile uint32_t *words, uint32_t count)
{
    ring->words = words;
    ring->count = count;
    ring->write = 0;
    ring->reserved = 0;
    ring->broken = !words || count < 2 * R3D_RING_FETCH || (count & (count - 1));
    return !ring->broken;
}

int r3d_ring_begin(struct r3d_ring *ring, uint32_t words, uint32_t engine_read)
{
    uint32_t used, whole;
    if (ring->broken) return 0;
    if (ring->reserved || !words || words > ring->count - R3D_RING_FETCH ||
        engine_read >= ring->count) {
        ring->broken = 1;
        return 0;
    }
    whole = (words + R3D_RING_FETCH - 1) & ~(uint32_t)(R3D_RING_FETCH - 1);
    used = (ring->write - engine_read) & (ring->count - 1);
    /* Never fill it completely: equal positions mean an empty ring. */
    if (whole >= ring->count - used) return 0;
    ring->reserved = whole;
    return 1;
}

void r3d_ring_word(struct r3d_ring *ring, uint32_t value)
{
    if (ring->broken || !ring->reserved) {
        ring->broken = 1;
        return;
    }
    ring->words[ring->write] = value;
    ring->write = (ring->write + 1) & (ring->count - 1);
    --ring->reserved;
}

void r3d_ring_config_reg(struct r3d_ring *ring, uint32_t reg, uint32_t value)
{
    if (reg < R3D_CONFIG_REG_START || reg >= R3D_CONFIG_REG_END || (reg & 3)) {
        ring->broken = 1;
        return;
    }
    r3d_ring_word(ring, R3D_PACKET3(R3D_OP_SET_CONFIG_REG, 1));
    r3d_ring_word(ring, (reg - R3D_CONFIG_REG_START) >> 2);
    r3d_ring_word(ring, value);
}

int r3d_ring_end(struct r3d_ring *ring)
{
    while (!ring->broken && (ring->write & (R3D_RING_FETCH - 1)))
        r3d_ring_word(ring, R3D_PACKET_PAD);
    ring->reserved = 0;
    return !ring->broken;
}
