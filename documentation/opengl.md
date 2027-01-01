# OpenGL support on Windows 9x

Where OpenGL comes from on Windows 9x, what the display driver must answer, and
what real OpenGL hardware support would need.

**Status (2026-12-31):** a wrong answer in the driver is fixed and tested on the
host. **No Windows version has loaded the driver yet.** There is no OpenGL
hardware support.

## Which Windows has OpenGL

| Windows | OpenGL included? | Notes |
| --- | --- | --- |
| Windows 95 OSR2 | Yes, version 1.1 | The first Windows 95 release with it |
| Windows 95 RTM | **No** | Microsoft offered it as a download, `OPENGL95.EXE` |
| Windows 98 and 98 SE | Yes, version 1.1 | Comes with the 3D screen savers |

The Windows 98 screen savers 3D Flower Box, 3D Flying Objects, 3D Maze, 3D Pipes
and 3D Text use it. They draw in software when there is no OpenGL hardware
driver, so **they make good first tests** for this display driver.

This repo does not contain `OPENGL32.DLL`, `GLU32.DLL` or `OPENGL95.EXE`. They
are Microsoft's.

## How Windows picks an OpenGL driver

1. A program calls `OPENGL32.DLL`, part of Windows.
2. That file asks the display driver for a name (escape `1101h`).
3. It looks the name up in the registry, under
   `HKLM\Software\Microsoft\Windows\CurrentVersion\OpenGLDrivers`.
4. The entry names a DLL: the installable client driver, or ICD.
5. If the display driver names nothing, Windows uses its own software OpenGL.

## The gap that was found

`vesamini.drv` answered step 2 with the name `SOFTWARE`, but this package has no
such driver and adds no such entry. What Windows does with a name that is not
registered is not documented in any source found so far. If another driver had
left a `SOFTWARE` entry behind, Windows could load that file instead.

| Problem | Fix | Tested |
| --- | --- | --- |
| Named an OpenGL driver that is not packaged | Names none, so step 5 applies | Run on the host |
| Unknown questions were answered with an error (-1) | Answered with 0, "not implemented", as Microsoft documents | Run on the host |

`tests/win9x-driver-escapes.c` runs the driver's own function. The original
fails 11 of its 14 checks. The build also rejects a driver file that still
contains such a name.

## Check in the QEMU test

1. Install the display driver as in [its guide](win98se-display.md).
2. In Display Properties, open Screen Saver, choose **3D Maze**, then Preview.
3. Repeat with **3D Pipes**, in 16-bit and 32-bit color.
4. Expect a correct but slow picture. A crash or a black window is a failure.

## Routes to better OpenGL

| Route | What it needs | Limit |
| --- | --- | --- |
| Hardware, on the Radeon | [The 3D engine skeleton](radeon-3d.md) as far as drawing, a shader generator, and an ICD | Largest job; only a test picture so far, in simulation |
| Microsoft's software OpenGL | Nothing more; works through step 5 | Slow; version 1.1 only |
| Software, with Mesa9x | Packaging its DLL and a registry entry | Its standard Windows 98 build needs SSSE3, which the HP's likely processors lack; its Windows 95 build has no SSE and is slower |

**Do not replace `OPENGL32.DLL` itself.** Mesa9x warns that this breaks programs
that depend on Microsoft's version, including the 3D screen savers. An ICD leaves
it in place.

### Why OpenGL may come before Direct3D

- **License:** the ICD header, `gldrv.h`, is published under the MIT license in
  Mesa. The Direct3D driver header in vmhal9x is not licensed for copying.
- **Shared work:** OpenGL 1.1 and Direct3D 3 to 8 both use fixed functions, so
  one shader generator can serve both.
- **Test programs:** the 3D screen savers come with Windows 98.

Mesa's ICD offers 19 functions, such as `DrvCreateContext`, `DrvSetPixelFormat`
and `DrvSwapBuffers`. Which of them Windows 98 calls still has to be checked. `DrvSetContext` hands Windows a table of 336 OpenGL 1.1
functions. The ICD should wait for the first triangle: before that, it could
only refuse to draw, and Windows already has a working software version.

## Sources

- [3D screen savers in Windows 98](http://www.activewin.com/tips/mmedia_tips_5.shtml)
- [ExtEscape return values](https://learn.microsoft.com/windows/win32/api/wingdi/nf-wingdi-extescape)
- [How Windows 98 picks an OpenGL driver](https://github.com/dividebysandwich/rust-dos/pull/119)
- [Mesa's `gldrv.h`](https://gitlab.freedesktop.org/mesa/mesa/-/blob/main/src/gallium/frontends/wgl/gldrv.h) and its list of ICD functions
- [Mesa9x](https://github.com/JHRobotics/mesa9x)
- [Microsoft Q154877: OpenGL 1.1 for Windows 95](https://ftp.zx.net.nz/pub/Patches/ftp.microsoft.com/MISC/KB/en-us/154/877.HTM)
