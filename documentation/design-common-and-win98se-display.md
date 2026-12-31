# Design: common section and Windows 98 SE display driver

**Status:** approved 2026-12-31. Steps 1 and 2 are done; step 3 needs a
Windows 98 SE virtual machine. Paths are relative to the repository root.

## Goal

1. Write each shared piece once, so a new OS does not mean reprogramming it.
2. Use that to build a real Windows 98 SE desktop display driver.

**Assumed purpose, to be corrected if wrong:** a usable Windows 98 SE desktop
on the HP Pavilion p6-2310 (Radeon HD 6410D candidate), not 3D gaming.

## Starting point (before step 1)

| Finding | Evidence | Consequence |
| --- | --- | --- |
| `R6410D.INF` is a non-installable skeleton; no `.DRV` or `.VXD` exists | `packaging/win95rtm/R6410D.INF` | Nothing works on Windows 95 RTM yet that could be ported |
| 16 copies of two little-endian readers exist in 11 files: 10 of the 16-bit reader, 6 of the 32-bit reader | `drivers/**` | First extraction; all copies return the same values |
| The two INF checkers repeat the same parser with small differences | `tools/verify_radeon_inf.py`, `tools/verify_rtl8111e_inf.py` | One parser, separate per-driver rules |
| The EDID decoder is generic, but sits in the Radeon folder | `drivers/display/radeon_hd_6410d/dvi_edid.c` | Move to the common section |
| The EDID pixel clock is `unsigned int`; the Win16 compiler makes that 16 bits, so 148,500 kHz (1080p60) becomes 17,428 | `dvi_edid.c`, `clock10k * 10u` | Must become `uint32_t` before any `.DRV` uses it |

## Rule for what is common

Code belongs in the common section only if **both** statements are true:

- It has at least two real users, or replaces existing duplicates.
- It makes no OS call, port access, or hardware write.

Similar-looking code that follows different rules stays separate. Examples:
USB class codes and PCI class codes; DOS memory and macOS memory reports.

## Layers

| Layer | Location | Shared by |
| --- | --- | --- |
| 1. Common | `common/` | Every OS and tool: DOS, macOS, Windows 95, Windows 98 SE |
| 2. OS family, display | `third_party/vmdisp9x/` | Windows 95 and Windows 98 SE |
| 2. OS family, WDM | `drivers/wdm/` | Windows 98 SE, Me, 2000 and XP |
| 3. Per OS | `packaging/wdm/`, `packaging/win95rtm/`, `packaging/win98se/` | Nothing; only what truly differs |

A layer may use the layers above it in this table, never those below it.

### Layer 1 contents

| File | Replaces |
| --- | --- |
| `common/whp_bytes.h` | The 16 little-endian reader copies, plus one added since |
| `common/whp_edid.{c,h}` | `dvi_edid.{c,h}`; the old Radeon names stay as aliases |
| `tools/whp_inf.py` | The parser repeated in both INF checkers |

Constraints:

- C code must compile with four compilers: Clang i386, native `cc`,
  OpenWatcom `wcc` (16-bit), and OpenWatcom `wcc386`.
- Existing commands, file names, public names, and tests keep working.
- Fixed-width types for anything that can exceed 65,535.
- Header-only byte readers, included by relative path as `probe_scope.h`
  already is, so existing build lines need no change.

### Layer 2 contents

The WDM lane has its own page: [WDM skeleton](wdm-skeleton.md). WDM does not
cover display drivers, so the display lane stays separate.

One display driver pair serves both systems: a Win16 `.DRV` and a 32-bit `.VXD`.
VMDisp9x already declares version `400h`. Velocity9x reports that Windows 95
rejected its mini-VDD stamped `40Ah`, and that a `400h` build loaded on both.

- Mode setting goes through the card's VESA BIOS (VBE 2.0 or later).
- Windows' DIB Engine does the drawing.
- Windows 98-only services are called only after a version check.

### Layer 3 contents

- `packaging/win98se/`: a new INF for the shared driver pair.
- `packaging/win95rtm/`: unchanged. It gains the shared pair only after
  separate Windows 95 RTM tests; passing on 98 SE is not evidence for 95.

## Approaches for the driver

| Approach | Gain | Cost |
| --- | --- | --- |
| **A. Pin VMDisp9x as a submodule (recommended)** | Working MIT base; clear origin; matches how Water and OpenWatcom are handled | Follows another project's structure |
| B. Copy selected VMDisp9x files here | Full control | Drifts from upstream; copies `ddk/*.h` files that carry no origin notice |
| C. Write from the Windows 95 DDK documentation | Entirely WHP-owned | Slowest; the needed DDK headers are not in hand |

Approach A pins commit `4bf7e8a170efae9dd85d73287cf2b2b75b54265d`. Only its
VESA pair is built. If its source needs changes, a WHP fork can replace the
upstream URL; creating one is a separate decision.

Velocity9x is GPLv3, so it is a reference only. No code is copied from it.

## Order of work

1. **Common section and WDM skeleton. Done 2026-12-31.** The byte readers, EDID
   decoder and INF parser are shared, and the existing tests still pass.
2. **Driver build. Done 2026-12-31.** `./build win98se-display-build` makes the
   pair with the pinned OpenWatcom fork and checks both files. See
   [the display driver notes](win98se-display.md).
3. **Windows 98 SE in QEMU.** The INF binds only to QEMU's standard VGA
   (`1234:1111`). Needs the owner's Windows 98 SE copy.
4. **HP Pavilion.** Only after the gate below.

## Gate before real hardware

All of these are required before a Radeon ID appears in an active INF line:

- A backup or spare disk, and a tested route back to `VGA.DRV`
- PCI ID confirmed on the HP with `WHPPROBE.EXE`
- Step 3 passed: install, mode change, DOS window, reboot, and uninstall
- VBE 2.0 or later with a linear framebuffer confirmed on the HP

## Success and limits

**Success:** Windows 98 SE in QEMU reaches a 16-bit or 32-bit color desktop at
1024x768 or higher, survives a reboot, and uninstalls back to standard VGA.

Not included:

- 3D or 2D acceleration
- Changes to the RTL8111E driver beyond the shared byte readers
- Direct Radeon register programming
- Windows Me and Windows NT-family support

Unknowns:

- Whether Windows 98 SE itself runs acceptably on the HP hardware
- Whether the HP's video BIOS offers the monitor's native resolution
- Whether Windows 95 RTM provides the 49-entry mini-VDD table VMDisp9x expects;
  with fewer entries its code skips registration without reporting it

## Sources

- [Velocity9x changelog, 1.2.0](https://github.com/michaeldale/velocity9x/blob/main/CHANGELOG.md)
- [Velocity9x Windows 95 Code 24 record](https://github.com/michaeldale/velocity9x/blob/main/docs/issues/2026-11-28-rv280-windows95-code24-minivdd.md)
- [VMDisp9x at the proposed pin](https://github.com/JHRobotics/vmdisp9x/tree/4bf7e8a170efae9dd85d73287cf2b2b75b54265d):
  `LICENSE`, `vmm.h` (`DDK_VERSION`), `vxd_main.c` (dispatch-table check)
- [WHP audio and display notes](readme-audio-display.md)
