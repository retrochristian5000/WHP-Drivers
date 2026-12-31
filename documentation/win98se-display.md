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
- The group A gaps below are fixed.
- The QEMU test above passes.

**Do not add the Radeon ID early.** A failed mode change can leave the screen
black at every normal start.

## VESA gaps (audit, 2026-12-31)

Read from pinned VMDisp9x `4bf7e8a` and compared with the VBE 3.0 standard.
"Proven" means the driver's own code was run and gave the wrong result.
None of these are fixed yet.

### A. Fix before any real graphics card

| Gap | Where | Effect | Evidence |
| --- | --- | --- | --- |
| Framebuffer address is guessed as `E0000000h` if the BIOS gives none, and one address is used for every mode | `VESA_init_hw` | Could write to another device's memory | Code reading |
| Framebuffer mapping failure and mode size against mapped memory are not checked | `VESA_init_hw`, `VESA_setmode_phy` | Could write outside mapped memory | Code reading |
| Line length ignores the VBE 3.0 field for linear modes | `VESA_init_hw` uses `BytesPerScanLine` | Skewed picture where the two differ | VBE 3.0 |
| Scaling a small mode onto a wide one divides width by height | `VESA_setmode_phy`, `scans` | 640x480 on 1920x1080 picks 4x, 2560x1920, and writes outside the screen memory | **Proven** |

### B. Wrong picture on some cards

| Gap | Where | Effect | Evidence |
| --- | --- | --- | --- |
| 8-bit-only modes have no pixel writer | `wram_blit` | Blank screen | Code reading |
| 24-bit pixels are placed at x, not 3x, with red and blue swapped | `writepx24` | Garbled picture | **Proven** |
| First larger mode is taken, not the closest | `VESA_modechoice` | Small image with wide borders | Code reading |
| Palette is read through the write register | `FBHDA_palette_get` | Wrong colors read back in native 8-bit modes | Code reading |
| Red, green and blue positions are assumed, not read | `VESA_init_hw` | Swapped colors on unusual cards | Code reading |

### C. Faster drawing path

| Gap | Where | Effect | Evidence |
| --- | --- | --- | --- |
| Port list offset is counted in words, but the standard uses bytes | `VESA_load_vbios_pm` | Reads the wrong table | VBE 2.0 and 3.0 |
| Selector uses the physical address and a wrong length | `VESA_load_vbios_pm` | Page flipping could fault | Code reading |

### D. VESA features not present

| Feature | VESA call | What it would add |
| --- | --- | --- |
| Custom refresh rate | `4F02h` with timing block, `4F0Bh` | Written upstream but switched off |
| Monitor data (EDID) | `4F15h` | The monitor's own best resolution; `common/whp_edid.c` can decode it |
| Monitor power saving | `4F10h` | Screen sleep |
| Save and restore video state | `4F04h` | Safer switching to and from full-screen DOS |

### What QEMU can and cannot show

A read-only boot test asked QEMU 8.2.2's standard VGA BIOS directly:

| Question | QEMU's answer | Meaning |
| --- | --- | --- |
| Custom pixel clock (`4F0Bh`) | Not supported | Refresh rates cannot be tested there |
| Different linear line length | Never, in 93 modes | Line-length gap stays hidden |
| Exact 32-bit mode for each size in `WHPDISP.INF` | Yes | Scaling bug stays hidden |
| Monitor data (`4F15h`) | Supported | EDID can be developed there |
| Power saving (`4F10h`) | Supported | Can be developed there |
| Protected-mode table (`4F0Ah`) | Not supported | Group C stays hidden |

**So a clean QEMU run does not clear the Radeon.** Group A must be fixed, and
the HP's own BIOS answers recorded, before its ID is enabled.

## Known limits, from VMDisp9x

- DOS programs in a window cannot change the video mode.
- Refresh rate cannot be set.
- Windows 95 RTM needs its own test; see
  [the design](design-common-and-win98se-display.md).

## Sources

- [VBE 3.0 standard](https://pdos.csail.mit.edu/6.828/2008/readings/hardware/vbe3.pdf)
- [VBE 2.0 standard](http://pcdosretro.gitlab.io/VBE20.pdf), function `0Ah` table layout
- [EDID through VBE/DDC](https://wiki.osdev.org/EDID)
- [VMDisp9x at the pinned commit](https://github.com/JHRobotics/vmdisp9x/tree/4bf7e8a170efae9dd85d73287cf2b2b75b54265d)
