/* Radeon HD 6410D (Sumo2): what its first drawing needs.
 *
 * From the Linux 3.10 radeon driver, which drew rectangles on this chip with
 * these shader programs: evergreen_blit_shaders.c and evergreen_blit_kms.c.
 * ./build test-radeon-3d-draw-linux checks every value against that source.
 *
 * Copyright 2010 Advanced Micro Devices, Inc.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE COPYRIGHT HOLDER(S) OR AUTHOR(S) BE LIABLE FOR ANY CLAIM, DAMAGES OR
 * OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 * ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 */
#ifndef WHP_R3D_DRAW_DATA_H
#define WHP_R3D_DRAW_DATA_H

#include <stdint.h>

/* For each corner: read x, y, s, t. Pass on the position and the place in the
 * source picture. */
static const uint32_t r3d_corner_program[] = {
    0x00000004uL, 0x80800400uL, /* run the 2 reads below */
    0x0000A03CuL, 0x95000688uL, /* position = R1 */
    0x00004000uL, 0x15200688uL, /* parameter 0 = R0; end */
    0x00000000uL, 0x00000000uL,
    0x3C000000uL, 0x67961001uL, 0x00080000uL, 0x00000000uL, /* R1 = x, y, 0, 1 */
    0x1C000000uL, 0x67961000uL, 0x00000008uL, 0x00000000uL  /* R0 = s, t, 0, 1 */
};

/* For each pixel: find its place in the source picture and copy the color. */
static const uint32_t r3d_pixel_program[] = {
    0x00000003uL, 0xA00C0000uL, /* run the 4 steps below */
    0x00000008uL, 0x80400000uL, /* run the lookup below */
    0x00000000uL, 0x95200688uL, /* color 0 = R0; end */
    0x00380400uL, 0x00146B10uL, 0x00380000uL, 0x20146B10uL, /* R0.xy = s, t here */
    0x00380400uL, 0x40146B00uL, 0x80380000uL, 0x60146B00uL,
    0x00000000uL, 0x00000000uL,
    0x00000010uL, 0x000D1000uL, 0xB0800000uL, 0x00000000uL  /* R0 = source pixel */
};

/* Commands that put the engine in a known state. The shader limits repeat what
 * r3d_chip.c wrote, with two differences. SQ_LDS_RESOURCE_MGMT was not set yet,
 * and the smaller shader kinds get 25 threads here, as this copy always had;
 * Linux's start-up rounds them down to 24. */
static const uint32_t r3d_known_state[] = {
    0xC0001200uL, 0x00000000uL,                 /* CLEAR_STATE */
    0xC0016800uL, 0x00000363uL, 0x00000000uL,   /* SQ_DYN_GPR_CNTL_PS_FLUSH_REQ */
    0xC0016800uL, 0x0000038BuL, 0x10001000uL,   /* SQ_LDS_RESOURCE_MGMT */
    0xC00B6800uL, 0x00000300uL,                 /* SQ_CONFIG and the next 10 */
    0xE4000002uL, 0x402E005DuL, 0x001F001FuL, 0x00170017uL, 0x00000000uL,
    0x00000000uL, 0x19191960uL, 0x00001919uL, 0x00550055uL, 0x00550055uL,
    0x00550055uL,
    0xC0012800uL, 0x80000000uL, 0x80000000uL,   /* CONTEXT_CONTROL */
    0xC0026F00uL, 0x00000000uL, 0x00000000uL, 0x00000000uL, /* vertex base 0 */
    0xC0036E00uL, 0x00000000uL,                 /* sampler 0: exact pixels */
    0x00000012uL, 0x00000000uL, 0x00000000uL,
    0xC0001800uL, 0x00000001uL                  /* MODE_CONTROL: DirectX 10/11 */
};

#endif
