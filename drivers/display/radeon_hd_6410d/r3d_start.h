/* Radeon HD 6410D 3D engine start-up SKELETON.
 *
 * STATUS: runs against a simulated engine only. No driver in this repo calls
 * it, and it has never touched a real Radeon. It sets up the chip, its power
 * controller and its command engine, then proves that the engine reads
 * commands. The first drawing is in r3d_draw.h.
 *
 * All hardware access goes through struct r3d_io, so one copy serves a VxD,
 * a WDM driver and the tests. C89.
 */
#ifndef WHP_R3D_START_H
#define WHP_R3D_START_H

#include <stdint.h>
#include "r3d_ring.h"
#include "radeon_hd_6410d.h"

#define R3D_RING_WORDS   16384u /* 64 KB */

/* What the reserved video memory holds, as byte offsets. */
#define R3D_AT_REPLY     (R3D_RING_WORDS * 4u)
#define R3D_AT_SAVED     (R3D_AT_REPLY + 4096u)
#define R3D_AT_CLEAR     (R3D_AT_SAVED + 4096u)
#define R3D_AT_SHADERS   (R3D_AT_CLEAR + 8192u)
#define R3D_AT_SOURCE    (R3D_AT_SHADERS + 4096u)
#define R3D_AT_BLANK     (R3D_AT_SOURCE + 16384u) /* must stay untouched */
#define R3D_AT_TARGET    (R3D_AT_BLANK + 4096u)   /* and so must 4 KB after it */
#define R3D_RESERVE      (R3D_AT_TARGET + 16384u + 4096u) /* 124 KB */

/* "window" is the length of the card's register area (PCI BAR 2). Registers
 * past its end are reached through an index and a data register, so nothing
 * else may use that pair during a call: not the video BIOS either. */
struct r3d_io {
    void *context;
    uint32_t window;
    uint32_t (*read)(void *context, uint32_t reg);
    void (*write)(void *context, uint32_t reg, uint32_t value);
    void (*wait_us)(void *context, uint32_t microseconds);
};

/* Facts a person or another part must have established first. All are needed. */
enum r3d_permit {
    R3D_PERMIT_HARDWARE_ID = 1,      /* PCI ID read on the real computer */
    R3D_PERMIT_REGISTERS_SEEN = 2,   /* its registers were read and reviewed */
    R3D_PERMIT_WAY_BACK = 4,         /* tested recovery to VGA.DRV */
    R3D_PERMIT_ALL = 7
};

enum r3d_stage {
    R3D_OFF = 0,
    R3D_COMMANDS_RUN = 1,  /* self-test passed: the engine obeys the ring */
    R3D_RECTANGLE_TESTED = 2, /* r3d_draw_test() passed: shaders, a source
                                 picture and a target work, in hidden memory */
    R3D_DRAWING_TESTED = 3 /* NOT REACHABLE: all that Direct3D or OpenGL needs,
                              such as triangles, depth and blending */
};

enum r3d_fault {
    R3D_OK = 0,
    R3D_FAULT_BAD_CALL,
    R3D_FAULT_FIRMWARE,        /* wrong size or not the reviewed file */
    R3D_FAULT_MEMORY_LAYOUT,   /* video memory registers make no sense */
    R3D_FAULT_NO_ANSWER,       /* registers read as all ones */
    R3D_FAULT_NOT_PERMITTED,
    R3D_FAULT_PAGE_TABLES,     /* something translates addresses already */
    R3D_FAULT_PIXELS,          /* the drawn picture is wrong */
    R3D_FAULT_RING_MEMORY,     /* ring memory does not hold data */
    R3D_FAULT_RING_PLACE,      /* outside video memory, or on the picture */
    R3D_FAULT_SCRATCH,         /* test register does not hold data */
    R3D_FAULT_STRAY_PIXELS,    /* drawing changed memory outside its target */
    R3D_FAULT_TIMEOUT,         /* the engine did not finish its commands */
    R3D_FAULT_WRONG_CHIP
};

struct r3d_file {
    const uint8_t *data;
    uint32_t size;
};

struct r3d_setup {
    struct whp_r6410d_pci_id id;
    unsigned permits;               /* R3D_PERMIT_ALL or nothing starts */
    volatile uint32_t *reserve;     /* CPU view of R3D_RESERVE bytes */
    uint32_t reserve_offset;        /* the same place, from the start of VRAM */
    uint32_t picture_bytes;         /* VRAM the desktop uses, from offset 0 */
    struct r3d_file pfp, me, rlc;   /* SUMO2_pfp, SUMO2_me, SUMO_rlc (.bin) */
};

struct r3d_device {
    struct r3d_io io;
    struct r3d_ring ring;
    volatile uint32_t *reserve; /* as in struct r3d_setup */
    uint32_t place;             /* its GPU address, in 256-byte units */
    enum r3d_stage stage;
    enum r3d_fault fault;
};

/* Every check that needs no register write runs first. If any fails, no
 * register has been written. A later failure halts the engine again. */
enum r3d_fault r3d_start(struct r3d_device *device, const struct r3d_io *io,
                         const struct r3d_setup *setup);

/* For the parts of this skeleton only. */
uint32_t r3d_read(struct r3d_device *device, uint32_t reg);
void r3d_write(struct r3d_device *device, uint32_t reg, uint32_t value);
void r3d_load(struct r3d_device *device, uint32_t reg, const struct r3d_file *file);

/* r3d_chip.c: the registers around the command engine. "place" is the reserved
 * memory's address in 256-byte units. */
void r3d_chip_set_up(struct r3d_device *device);
void r3d_power_set_up(struct r3d_device *device, volatile uint32_t *reserve,
                      uint32_t place, const struct r3d_file *rlc);
int r3d_queue_drawing_defaults(struct r3d_device *device);
/* Only the register part of those defaults. The caller reserves the room. */
void r3d_queue_default_registers(struct r3d_ring *ring);

/* Hand queued commands to the engine. Returns 1 on success. */
int r3d_submit(struct r3d_device *device);

void r3d_stop(struct r3d_device *device);

/* The only thing DirectX code may ask. 0 until all it needs has been tested;
 * a rectangle alone does not count. */
int r3d_may_report_direct3d(const struct r3d_device *device);

#endif
