# Patches for VMDisp9x

`./build win98se-display-build` applies these, in number order, to a copy of
the pinned source. `third_party/vmdisp9x` itself is never changed. A patch
that no longer applies exactly stops the build.

| Patch | Fixes |
| --- | --- |
| `0001-vesa-memory-safety.patch` | Guessed address, line length, memory limits, scaling |
| `0002-vesa-picture.patch` | 8-bit and 24-bit drawing, borders, color layout, mode choice, palette reads |
| `0003-vesa-page-flipping-table.patch` | Reading the BIOS's 32-bit table; skipped when page flipping is off |
| `0004-directdraw-claims.patch` | DirectDraw abilities the 32-bit half lacks; shared memory 2 bytes short |
| `0005-opengl-claims.patch` | Naming an OpenGL driver that is not packaged; unknown escapes answered as errors |

The rules the VESA patches call are in `drivers/display/win9x/vesa_rules.h`, which the
host tests run too. VMDisp9x is MIT licensed; so are these changes.
