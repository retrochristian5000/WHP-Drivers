/* Radeon HD 6410D: the first drawing, in hidden video memory. C89.
 *
 * STATUS: runs against a simulated engine only, like the rest of r3d_*.
 */
#ifndef WHP_R3D_DRAW_H
#define WHP_R3D_DRAW_H

#include "r3d_start.h"

#define R3D_PICTURE_SIDE 64u /* pixels, 4 bytes each */

/* Let the engine copy a picture with its shaders, then check every pixel with
 * the processor. Call it once, after r3d_start() succeeded. On success the
 * stage becomes R3D_RECTANGLE_TESTED. On failure the engine is halted. */
enum r3d_fault r3d_draw_test(struct r3d_device *device);

/* Pixel "index" of the test picture. No two are the same. */
uint32_t r3d_test_pixel(uint32_t index);

#endif
