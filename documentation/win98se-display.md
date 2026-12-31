# Windows 98 SE display driver (GDI support)

Gives Windows 98 SE a normal desktop at higher resolutions and colors, using
the card's own VESA BIOS. There is no 3D and no hardware-accelerated drawing.
2D DirectDraw for games works in software; see [DirectX support](directx.md).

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

The `.drv` and `.vxd` are built from [VMDisp9x](https://github.com/JHRobotics/vmdisp9x),
MIT License, pinned at `4bf7e8a` in `third_party/vmdisp9x`. The build works on
a copy and applies the fixes in [`patches/vmdisp9x`](../patches/vmdisp9x/README.md).
The license text ships beside the driver as `VMDISP9X.TXT`.

## Build

```sh
git submodule update --init --recursive third_party/vmdisp9x third_party/vmhal9x
./build test-win98se-display      # setup file and GDI checks; no compiler
./build.sh bootstrap-watcom       # once, if OpenWatcom is not built yet
./build win98se-display-build     # needs gcc-mingw-w64-i686; writes .build/win98se-display/
```

## First test, in QEMU only

1. Install Windows 98 SE in a virtual machine and take a snapshot.
2. Start QEMU with `-vga std`, and copy these built files into the guest:
   `WHPDISP.INF`, `vesamini.drv`, `vesamini.vxd`, `vmdisp9x.dll`, `vmhal9x.dll`,
   and both license texts.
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
- `WHPPROBE /V` on the HP reports VESA 2.0 or later and a usable linear mode.
- The QEMU test above passes.

**Do not add the Radeon ID early.** A failed mode change can leave the screen
black at every normal start.

## VESA support (audited and patched 2026-12-31)

Checked against the VBE 3.0 standard. "Run" means the driver's own code runs in
the tests; "Rule" means its decision is tested but the VxD code around it is
only compiled. **No fix here has run inside Windows yet.**

### Fixed: could write to the wrong memory

| Problem | Fix | Tested |
| --- | --- | --- |
| Address guessed as `E0000000h` when the BIOS gave none | Modes without an address are refused | Rule |
| Line length ignored the VBE 3.0 linear field | The linear field is used when present | Rule |
| Mapping failure and mode size were not checked | Only modes that fit the mapped memory are kept | Rule |
| One address was used for every mode | Each mode draws at its own address | Compiled only |
| Scaling 640x480 onto 1920x1080 picked 4x | Largest size that fits both ways, here 2x | Run |

### Fixed: wrong picture

| Problem | Fix | Tested |
| --- | --- | --- |
| 24-bit pixels were misplaced, with red and blue swapped | Correct position and order | Run |
| 8-bit-only modes stayed blank | Color numbers are copied directly | Run |
| Borders showed old video memory | Cleared to black | Compiled only |
| First larger mode was taken | The closest mode is taken | Rule |
| Palette was read through the write register | Read register used | Compiled only |
| Unusual color layouts were drawn wrongly | Those modes are skipped | Rule |

### Fixed but switched off: page flipping

The BIOS's 32-bit table was read at the wrong offset and mapped at the wrong
address. Both are corrected, but no BIOS available here offers the table, so
this is **untested**. `WHPDISP.INF` sets `HWDoubleBuffer` to 0, and the driver
then never loads or runs that BIOS code.

### Still missing

| Feature | VESA call | What it would add |
| --- | --- | --- |
| Custom refresh rate | `4F02h` with timing block, `4F0Bh` | Written upstream but switched off |
| Monitor data (EDID) in the driver | `4F15h` | The monitor's own best resolution |
| Monitor power saving | `4F10h` | Screen sleep |
| Save and restore video state | `4F04h` | Safer switching to and from full-screen DOS |

One more item to check on real hardware: the driver places its BIOS buffer at
`B0000h`, which could clash with a memory manager that uses that area.

### What each QEMU card can test

From `WHPPROBE /V` under FreeDOS in QEMU 8.2.2:

| Card | Linear modes | 32-bit modes | Monitor data | Good for |
| --- | --- | --- | --- | --- |
| `ati-vga` | 67 | 20 | Yes | A second BIOS; not like the HD 6410D |
| `cirrus` | 16 | None | No | 8-bit and 24-bit drawing |
| `std` | 75 | 20 | Yes | First install |
| `vmware` | 75 | 20 | No | No monitor data |

None of them has a different linear line length or the 32-bit table. **So a
clean QEMU run does not clear the Radeon.**

### Record the HP's answers

Start the HP from a plain DOS disk, not from Windows, and run:

```
WHPPROBE /V > VESA.TXT
```

It asks questions only and sets no video mode. Lines marked `NO-ADDRESS`,
`LINE-DIFFERS`, `COLOR-LAYOUT` or `TOO-BIG` are the ones that matter.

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
