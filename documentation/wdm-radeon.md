# WDM and the Radeon's 3D hardware

What a Windows Driver Model (WDM) driver can do for the Radeon HD 6410D, and
the first one: a reader that shows the card's registers from inside Windows.

**Status (2026-12-31):** built, and installed, started, asked and removed under
Wine. **No Windows version has loaded it, and it has never seen a real Radeon.**

## Where WDM helps with 3D

| Job | WDM? | Why |
| --- | --- | --- |
| Draw the Windows 98 SE desktop | No | That needs the `.DRV` and mini-VDD pair |
| Draw the Windows 2000 and XP desktop | No | That needs a display DLL and a video miniport |
| Final 3D engine on Windows 98 SE | No | The mini-VDD owns the card and changes its modes; two owners would clash |
| Read the card's registers | **Yes, done** | Windows can map them, so nothing has to be written |
| Try the 3D engine in hidden memory | **Yes, next** | The desktop can stay on plain VGA, and one driver serves 98 SE, Me, 2000 and XP |

The last row is the real gain. A fault in a test driver is easier to find than
one in the driver that also draws the screen. It must wait for the readings
below.

## The register reader

| File | Job |
| --- | --- |
| `R3DREAD.EXE` | Asks the driver, shows the answer, saves `RADEON.TXT` |
| `WHPR3D.INF` | Installs a made-up test device, `*WHP0002` |
| `WHPR3D.SYS` | Windows 98 SE and Me |
| `WHPR3DNT.SYS` | Windows 2000 and XP |

The sources are in `drivers/wdm/radeon/`. The register list is
`r3d_survey.c` in the Radeon folder, so a DOS tool can share it.

### Why two driver files

Windows 98 SE ignores the normal WDM request for a card's PCI settings. The
only method known to work there is PCI's own ports, `CF8h` and `CFCh`. Those
are safe with interrupts off on Windows 98, which uses one processor. They are
not safe on Windows 2000 and XP with two processor cores, so that file asks
Windows instead, through `HalGetBusDataByOffset`. **Each file checks the
Windows version and refuses to load on the wrong family.**

[Windows 98 SE and XP compared](wdm-98-and-xp.md) lists every difference the
drivers handle.

### What it refuses

It reads no register unless all of these hold:

- Exactly one Radeon HD 6410D (`1002:9644` or `1002:9645`) is on bus 0.
- Its memory access is switched on.
- Its register address is real memory below 4 GB, on a 64 KB line.
- Windows agrees to map it.
- The first register read does not come back as all ones.

It never writes to the card or to its PCI settings. On Windows 98 it does write
the PCI address port, which selects what to read, and then restores it. A
[DOS](radeon-3d.md) or port-based reader would also have to write the card's
index register.

## Build and test

```sh
./build test-wdm            # rules, report and INF checks; no toolchain needed
./build smoke-wdm           # builds the .SYS files; pinned LLVM and Water needed
./build build-r3dread       # builds R3DREAD.EXE; MinGW needed
./build test-wdm-emulated   # optional; needs the "unicorn" Python package
./build test-wdm-wine       # optional; needs Wine and MinGW
```

| Test | What it shows |
| --- | --- |
| Emulated | Both files answer correctly with a simulated card, refuse 12 bad situations, and never write to it |
| Host | Report text, warnings, and that a silent chip is read only once |
| Wine | A driver system we did not write accepts the INF and `WHPR3DNT.SYS`, and `R3DREAD.EXE` gets its answer |

Wine has no PCI bus, so its right answer is "no Radeon HD 6410D found". **Wine
does not cover `WHPR3D.SYS`, the Windows 98 file.** That one has only run on the
emulated processor.

## First test on Windows

1. Use a disposable Windows 98 SE virtual machine with a snapshot. Copy the
   four files into one folder.
2. In Add New Hardware, choose the device by hand and point it to `WHPR3D.INF`.
3. Run `R3DREAD.EXE`. "No Radeon HD 6410D found" is the right answer there.
4. Disable the device, enable it, remove it, and restart.
5. Only then try the HP, with a spare disk. Send back `RADEON.TXT`.

On Windows XP, use an administrator account: the setup file lets nobody else
open the driver. XP may also warn that the driver is not signed.

Seven routines still need step 2 on Windows 98 SE, because no Windows 98 source
here lists them. They are marked `[WDM]` in the two `ntoskrnl.def` files.

## Sources

- [ES1969 Windows 98 SE WDM port](https://github.com/leecher1337/es1969/pull/7):
  `src/win98/README.md` and `cfg98.cpp` at `d383cd4`, for the PCI ports
- [Linux 6.12 radeon driver](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/radeon):
  `evergreend.h`, `evergreen_reg.h` and `radeon_device.c`
- Microsoft: [HalGetBusDataByOffset](https://learn.microsoft.com/windows-hardware/drivers/ddi/ntddk/nf-ntddk-halgetbusdatabyoffset)
- Microsoft: [MmMapIoSpace](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/nf-wdm-mmmapiospace)
- Microsoft: [Windows Me, 98 and 95 use one processor](https://ftp.zx.net.nz/pub/archive/ftp.microsoft.com/MISC/KB/en-us/193/645.HTM), article 193645 (archived copy)
