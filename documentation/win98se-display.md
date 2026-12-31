# Windows 98 SE display driver (GDI support)

Gives Windows 98 SE a normal desktop at higher resolutions and colors, using
the card's own VESA BIOS. There is no 3D and no hardware-accelerated drawing.

**Status (2026-12-31):** builds and passes file checks.
**No Windows version has loaded it yet.** It installs only on QEMU's test card.

## How GDI reaches the screen

| Step | Part | Supplied by |
| --- | --- | --- |
| 1. A program draws | GDI | Windows |
| 2. GDI calls the display driver by number | `vesamini.drv`, 16-bit | This build |
| 3. The driver hands drawing to the DIB Engine | `DIBENG.DLL` | Windows |
| 4. The DIB Engine writes pixels to the framebuffer | Video memory | The card |
| Mode changes | `vesamini.vxd`, 32-bit, through the VESA BIOS | This build |

The built driver exports all 38 GDI entry points and uses 35 DIB Engine
routines. `tools/verify_win9x_drv.py` checks both on every build.

## Source

Both files are built from [VMDisp9x](https://github.com/JHRobotics/vmdisp9x),
MIT License, pinned at `4bf7e8a` in `third_party/vmdisp9x`. No source changes
are made here. The license text ships beside the driver as `VMDISP9X.TXT`.

One compiler warning is expected in `vxd_vesa.c`: a constant has nine F digits
where eight were meant. The compiler trims it to the intended value.

## Build

```sh
git submodule update --init --recursive third_party/vmdisp9x
./build test-win98se-display      # setup file and GDI checks; no compiler
./build.sh bootstrap-watcom       # once, if OpenWatcom is not built yet
./build win98se-display-build     # writes .build/win98se-display/
```

## First test, in QEMU only

1. Install Windows 98 SE in a virtual machine and take a snapshot.
2. Start QEMU with `-vga std`, and copy the four built files into the guest.
3. In Display Properties, choose the adapter by hand and point it to
   `WHPDISP.INF`.
4. Restart. Check 640x480 in 16-bit color, then 1024x768 in 32-bit color.
5. Open and close a DOS window, restart again, then change back to
   **Standard Display Adapter (VGA)**.

If the screen stays black, start in Safe Mode and choose the standard VGA
adapter there.

## AMD Radeon HD 6410D

The same driver pair should suit the Radeon, because it needs only a VESA 2.0
or later BIOS with a linear framebuffer. Its IDs stay as comments in the setup
file until all of these are done:

- A backup or spare disk is ready, with a tested way back to `VGA.DRV`.
- `WHPPROBE.EXE` confirms the graphics PCI ID on the HP.
- The HP's video BIOS is confirmed as VESA 2.0 or later.
- The QEMU test above passes.

**Do not add the Radeon ID early.** A failed mode change can leave the screen
black at every normal start.

## Known limits, from VMDisp9x

- DOS programs in a window cannot change the video mode.
- Refresh rate cannot be set.
- Windows 95 RTM needs its own test; see
  [the design](design-common-and-win98se-display.md).
