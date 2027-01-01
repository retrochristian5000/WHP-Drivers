# DirectX support on Windows 98 SE

What games can expect from this display driver, and what is still missing.

**Status (2026-12-31):** 2D DirectDraw support builds and passes its picture
tests under Wine. **No Windows version has loaded it yet.** There is no
Direct3D hardware support, and the driver says so.

## Where support is needed

| Layer | Used by | State |
| --- | --- | --- |
| Direct3D 3 to 7, fixed functions | About 1996 to 2000 | **Missing in the driver.** Games that accept Microsoft's software 3D may run slowly |
| Direct3D 8, fixed functions | About 2000 to 2003 | **Missing.** Needs a 3D driver |
| Direct3D 8 and 9 shaders | From about 2001 | **Missing**, also in the upstream 3D code |
| DirectDraw, 2D | 2D games, menus, video players | Built here, in software |
| DirectDraw, hardware page flipping | Full-screen 2D games | Reported as unavailable while flipping is switched off; untested |
| DirectInput | Keyboard, mouse, joystick | Not a display matter; no work here |
| DirectSound | Game sound | Belongs to the audio driver, which makes no sound yet |
| Waiting for the screen refresh | Smooth motion, game speed | **Missing.** The wait returns at once; its status is only a timer |

The years are a rough guide, not a rule.

## How DirectDraw reaches the screen

| Step | Part | Supplied by |
| --- | --- | --- |
| 1. A game calls DirectDraw | `DDRAW.DLL` | Windows / DirectX |
| 2. DirectDraw asks the display driver for its 32-bit half | `vesamini.drv` | This build |
| 3. The 32-bit half draws | `vmhal9x.dll` | This build, new |
| 4. It learns where video memory is | `vmdisp9x.dll`, then `vesamini.vxd` | This build, new |

**The gap that was found:** `vesamini.drv` has always named `vmhal9x.dll`, but
the package did not contain it. The setup file and its checker now require it.

## Source

Both DLLs are built from [vmhal9x](https://github.com/JHRobotics/vmhal9x), MIT
License, pinned at `c018826` in `third_party/vmhal9x`. The build works on a
copy and applies the fixes in [`patches/vmhal9x`](../patches/vmhal9x/README.md).

This is a 2D-only build. It leaves out the Direct3D code, the hooks that patch
other programs for Wine's DLLs, and `d3dhal_ddk.h`. That header carries a
Microsoft "All Rights Reserved" notice. The build deletes it from its work
copy first, so it cannot be used by accident.

## Problems found and fixed

The unmodified DLL fails 230 of the 1,242 checks. The patched one passes them all.

| Problem | What a game would show |
| --- | --- |
| 32-bit color keys compared the unused top byte | Solid boxes around sprites |
| Copies inside one surface ignored overlap | Smeared scrolling |
| Direct3D hardware was reported with no 3D library installed | A 3D game starts and draws nothing |
| Mirroring was reported but ignored | Sprites facing the wrong way |
| Small copies and fills at the top left covered whole rows | Large areas overwritten |
| Stretched copies used the source's top position as a left position | Wrong part of the sprite sheet |
| The 16-bit half sized the shared memory 2 bytes short | A write past its end at startup |
| Unlocking an off-screen surface also unlocked the screen | Mouse pointer or redraw faults |
| Unsupported work (target color key, rotation) was drawn as a plain copy | Wrong picture |

For work it does not do, the driver now answers "not handled". Microsoft
documents that DirectDraw then uses its own routine.

## Tests

```sh
git submodule update --init --recursive third_party/vmdisp9x third_party/vmhal9x
./build win98se-display-build   # also needs gcc-mingw-w64-i686
./build test-win9x-ddraw        # opt-in; also needs 32-bit Wine
```

| Test | What it shows |
| --- | --- |
| `tests/win9x-ddraw-hal.c` | The built DLL's fills, copies, flips and locks match a pixel-by-pixel reference in 8, 16, 24 and 32-bit color |
| `tests/win9x-ddraw-layout.c` | The 16-bit and 32-bit compilers agree on the shared memory layout; the build stops if not |
| `tools/verify_win9x_dll.py` | Load address, shared sections, Windows version, exports and imports |

**Not shown by these tests:** that Windows 98 SE loads the files, that
DirectDraw accepts the reported abilities, or how fast it is.

## Check in the QEMU test

1. Install the display driver as in [its guide](win98se-display.md).
2. Run `DXDIAG` and open the Display tab.
3. Run the DirectDraw test. Expect a pass in a window and full screen.
4. Direct3D acceleration should be shown as **not available**. If it is shown
   as available, stop and report it.

## Next steps for 3D

| Route | What it needs | Limit |
| --- | --- | --- |
| Program the Radeon's own 3D engine | Register survey, first triangle, memory manager, shader generator | Largest job in this repo; [a skeleton](radeon-3d.md) sets up the chip and draws a test rectangle, in simulation only |
| Software 3D with vmhal9x and Mesa9x | A Mesa9x build for this processor, and a replacement for `d3dhal_ddk.h` | Slow; no bump mapping or shaders |

**Mesa9x's standard Windows 98 build needs SSSE3. The A4 processors with
Radeon HD 6410D graphics stop at SSE3 and SSE4a.** Mesa9x also has a slower
Windows 95 build without SSE, which would fit. Confirm the HP's exact processor
first.

OpenGL may be the cleaner first route to hardware 3D: its driver header is MIT
licensed. See [OpenGL support](opengl.md).

Before 3D, the screen refresh wait is the better next job: 2D games need it
too, and it can use the VESA BIOS or the standard VGA status port.

## Sources

- [A4-3000 processor list](https://www.cpu-monkey.com/en/cpu_group-amd_a4_3000), instruction sets and graphics
- [DdBlt callback](https://learn.microsoft.com/windows/win32/api/ddrawint/nc-ddrawint-pdd_surfcb_blt), color key rule
- [DirectDraw driver return codes](https://learn.microsoft.com/windows/win32/devnotes/-dxgkernel-ntgdiddblt), "not handled"
- [Mesa9x requirements](https://github.com/JHRobotics/mesa9x)
- [vmhal9x at the pinned commit](https://github.com/JHRobotics/vmhal9x/tree/c01882648b815dac9576b338e051fcf92bbbda20)
