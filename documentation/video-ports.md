# Video ports: DVI and VGA on the HP Pavilion p6-2310

HP lists one DVI and one VGA port for the built-in graphics, usable at the same
time. Built-in video is off while a graphics card is installed.

**Status (2026-12-31):** the tools below work on made-up data, in real DOS and
under Wine. **No tool has read the HP yet.** The DVI variant below was seen on
the HP itself; the rest of the wiring is what we expect, not what we know.

## The DVI socket is DVI-D

Seen on the HP by its owner (2026-12-31): the socket has no separate analog
pins. Those are the four around the flat blade, and only DVI-I and DVI-A have
them.

| Variant | Around the flat blade | Three rows of | Carries |
| --- | --- | --- | --- |
| DVI-A | 4 pins | 5, 3 and 4 pins | Analog only |
| **DVI-D, dual link** | **None** | 8 pins | Digital, up to 330 MHz |
| **DVI-D, single link** | **None** | 6 pins, with a gap in the middle | Digital, up to 165 MHz |
| DVI-I, dual link | 4 pins | 8 pins | Digital and analog |
| DVI-I, single link | 4 pins | 6 pins, with a gap in the middle | Digital and analog |

What follows for us:

- **The DVI driver only needs the digital way.** No analog output, and no
  guessing which kind of monitor is attached.
- **A plain DVI to VGA adapter cannot work here.** An analog monitor needs the
  VGA port.
- **The link type is still open.** A socket can have all 24 holes and still be
  wired for a single link, so `WHPPROBE /D` is asked as well. Until then, use
  the lower limit of 165 MHz. It is enough for 1920 by 1200 at 60 Hz with
  reduced blanking.
- **If `/D` says DVI-I, the socket wins** on the analog question: a BIOS table
  can list a way that the board maker did not connect.

## The two ports are not alike

| Port | Expected way out | What that means for a driver |
| --- | --- | --- |
| DVI | A digital output of the Radeon, straight to the socket | The simpler one: set the output to DVI and choose a clock |
| VGA | A digital output as DisplayPort, then a converter in the A55 chipset | The Radeon has to bring up a DisplayPort link first, even for an old analog monitor |

Reviews of this platform place the VGA converter in the chipset, and Linux has
code for AMD's `NUTMEG`, a DisplayPort to VGA converter. Whether this board is
built that way is exactly what `WHPPROBE /D` shows.

**If we set modes ourselves one day, DVI should come first.** Until then the
video BIOS handles both ports, and the Windows 98 SE display driver only asks
the BIOS for a mode.

## Read the wiring: `WHPPROBE /D`

```text
WHPPROBE /D > PORTS.TXT
```

AMD's video BIOS holds a table of its ports. This command reads that table from
the copy at `C0000h`. It reads memory only: no register, no BIOS call, no mode
change. It is safe to run at any time from plain DOS.

Example, from a **made-up** BIOS:

```text
Video BIOS made for PCI 1002:9644
1. DVI-D, from digital output 0, link A
   Converted on the way: none
   Digital limit: 165 MHz pixel clock
   Plug-detect signal: 1
2. VGA, from digital output 2, link A
   Converted on the way: NUTMEG, DisplayPort to VGA
   Plug-detect signal: 2
```

| Line | Why it matters |
| --- | --- |
| Converted on the way | Tells whether VGA needs a DisplayPort link |
| Digital limit | Faster screen modes must not be used on this port |
| DVI-D or DVI-I | Should agree with the socket: DVI-D |
| Plug-detect signal | The number that tells a driver when a monitor is connected |
| Video BIOS made for PCI | The Radeon's PCI ID, from a second source |

After a pure UEFI start there may be no video BIOS at `C0000h`. Starting plain
DOS needs the legacy mode, which provides it.

## See what is plugged in: `R3DREAD.EXE`

The [Windows register reader](wdm-radeon.md) also reads the six plug-detect
signals and whether each of the two screens is sending a signal:

```text
Plug-detect 1: a monitor answers
Plug-detect 2: nothing plugged in
```

Match the numbers with `PORTS.TXT`. A signal that the BIOS left switched off is
not reported, because its answer means nothing. VGA may have no plug-detect of
its own.

## What the tools cannot tell yet

- **Which screen feeds which port.** Linux names the registers for a later chip
  family only, so they are not used here.
- **The best size of each monitor.** `WHPPROBE /V` reads the data of one
  monitor through the BIOS, and the BIOS chooses which.

## Files and tests

| File | Job |
| --- | --- |
| `drivers/display/radeon_hd_6410d/atom_ports.c`, `.h` | Reads the port table; shared by every OS |
| `drivers/display/radeon_hd_6410d/r3d_survey.c` | The plug-detect registers |
| `tests/atom-ports*` | Made-up BIOSes and the tests |

```sh
./build test-video-ports                                   # no AMD file needed
./build test-video-ports-linux <linux 6.12 radeon folder>  # optional
```

| Test | Result |
| --- | --- |
| Against Linux 6.12's own reader | 72,584 ports in 50,001 made-up BIOSes read the same |
| Damaged BIOSes | 20,000 read without leaving the BIOS or running on |
| FreeDOS in QEMU 8.2.2 | Right answers for a made-up AMD BIOS, a damaged one, and two of other kinds |

## Readings wanted from the HP

1. From plain DOS, `WHPPROBE /D > PORTS.TXT`, `WHPPROBE /V > VESA.TXT` and
   `WHPPROBE /R > PCI.TXT`.
2. `/V` three times if you can: with only the DVI monitor, only the VGA
   monitor, and both. That shows which monitor the BIOS prefers.

## Sources

- BARCO: [DVI demystified](https://www.avnetwork.com/avnetwork/sony-unviels-two-new-projectors), for the pins around the blade and in the middle
- HP: [Pavilion p6-2310 specifications](https://support.hp.com/vn-en/document/c03513433)
- Hardware Canucks: [Llano review, chipset page](https://hardwarecanucks.com/forum/threads/amd-a8-3850-apu-review-llano-hits-the-desktop.44338/), for the converter in the A55 and A75
- L-com: [DVI configurations](https://lists.l-com.com/Content/Images/Downloadables/Tips/DMB601MF_Tips.pdf), for the pin rows
- [Linux 6.12 radeon driver](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/radeon): `atom.c`, `atombios.h`, `ObjectID.h`, `radeon_atombios.c`, `radeon_connectors.c` for the 165 MHz rule, `radeon_encoders.c`, and `evergreen.c` for plug detection
