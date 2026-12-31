/* Radeon HD 6410D 3D engine start-up SKELETON.
 *
 * STATUS: runs against a simulated engine only. No driver in this repo calls
 * it, and it has never touched a real Radeon. It gets as far as proving that
 * the engine reads commands. It draws nothing.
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
#define R3D_RESERVE      (R3D_RING_WORDS * 4u + 4096u) /* ring + reply page */

struct r3d_io {
    void *context;
    uint32_t (*read)(void *context, uint32_t reg);
    void (*write)(void *context, uint32_t reg, uint32_t value);
    void (*wait_us)(void *context, uint32_t microseconds);
};

/* Facts a person or another part must have established first. All are needed. */
enum r3d_permit {
    R3D_PERMIT_HARDWARE_ID = 1,      /* PCI ID read on the real computer */
    R3D_PERMIT_POWER_CONTROLLER = 2, /* RLC firmware is loaded and running */
    R3D_PERMIT_WAY_BACK = 4,         /* tested recovery to VGA.DRV */
    R3D_PERMIT_ALL = 7
};

enum r3d_stage {
    R3D_OFF = 0,
    R3D_COMMANDS_RUN = 1,  /* self-test passed: the engine obeys the ring */
    R3D_DRAWING_TESTED = 2 /* NOT REACHABLE: no code here sets this */
};

enum r3d_fault {
    R3D_OK = 0,
    R3D_FAULT_BAD_CALL,
    R3D_FAULT_FIRMWARE,        /* wrong size or not the reviewed file */
    R3D_FAULT_MEMORY_LAYOUT,   /* video memory registers make no sense */
    R3D_FAULT_NO_ANSWER,       /* registers read as all ones */
    R3D_FAULT_NOT_PERMITTED,
    R3D_FAULT_RING_MEMORY,     /* ring memory does not hold data */
    R3D_FAULT_RING_PLACE,      /* outside video memory, or on the picture */
    R3D_FAULT_SCRATCH,         /* test register does not hold data */
    R3D_FAULT_TIMEOUT,         /* the engine did not run the test command */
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
    struct r3d_file pfp, me;        /* SUMO2_pfp.bin and SUMO2_me.bin */
};

struct r3d_device {
    struct r3d_io io;
    struct r3d_ring ring;
    enum r3d_stage stage;
    enum r3d_fault fault;
};

/* Every check that needs no register write runs first. If any fails, no
 * register has been written. A later failure halts the engine again. */
enum r3d_fault r3d_start(struct r3d_device *device, const struct r3d_io *io,
                         const struct r3d_setup *setup);

/* Hand queued commands to the engine. Returns 1 on success. */
int r3d_submit(struct r3d_device *device);

void r3d_stop(struct r3d_device *device);

/* The only thing DirectX code may ask. 0 until drawing has been tested. */
int r3d_may_report_direct3d(const struct r3d_device *device);

#endif
