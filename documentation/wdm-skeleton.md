# WDM skeleton

A small Windows Driver Model (WDM) driver to copy when starting a new driver.
It starts, stops and unloads, and touches no hardware.

**Status (2026-12-31):** builds as a real 32-bit `.SYS` and passes simulated
tests. **No Windows version has loaded it yet.** The
[Radeon register reader](wdm-radeon.md) uses the same start and stop code, and
Wine's separate driver system loads, starts and removes that one.

## Where WDM helps

| Driver type | Use this skeleton? | Reason |
| --- | --- | --- |
| Audio (HDA) | Partly | WDM audio drivers normally plug into Microsoft's PortCls |
| Display | **No** | Each Windows family has its own display model; see below. A separate [helper that only reads the card](wdm-radeon.md) is possible |
| Network (RTL8111E) | No | NDIS miniports have their own entry points |
| Storage | No | Windows 98 loads disk drivers through IOS, not the WDM loader |
| USB devices | Yes | USB drivers on Windows 98 must be WDM |

Display drivers by system:

| System | Display model |
| --- | --- |
| Windows 95, 98 and Me | Win16 `.DRV` plus mini-VDD `.VXD` |
| Windows 2000 and XP | Display DLL plus video miniport (XDDM) |
| Windows Vista and later | WDDM |

So the WDM skeleton does not replace the shared Windows 9x display driver in
[the design](design-common-and-win98se-display.md). Both can use `common/`.

## Which systems

| System | WDM version | Skeleton target? |
| --- | --- | --- |
| Windows 95 RTM | None | **No** |
| Windows 98 and 98 SE | 1.0 | 98 SE yes; original 98 not planned |
| Windows Me | 1.05 | Yes |
| Windows 2000 | 1.10 | Yes |
| Windows XP | 1.20 | Yes |
| Windows Vista and later, 32-bit | 6.0 | Possible; signing rules not studied |
| Any 64-bit Windows | Varies | No; this is a 32-bit driver |

## Files

| Path | Purpose |
| --- | --- |
| `drivers/wdm/skeleton/driver.c` | Windows glue: requests, power, add and remove |
| `drivers/wdm/skeleton/ntoskrnl.def` | The only kernel routines it may import |
| `drivers/wdm/skeleton/whp_wdm_control.h` | Optional: lets programs ask the driver something |
| `drivers/wdm/skeleton/pnp_core.{c,h}` | Start/stop/remove rules, no OS calls |
| `packaging/wdm/WHPWDM.INF` | Test-only setup for a virtual device |
| `tools/verify_wdm_inf.py` | Refuses any change that could bind hardware |
| `tools/verify_wdm_sys.py` | Refuses files Windows 98 SE or NT would misload |

## Differences the skeleton already handles

The full comparison is in [Windows 98 SE and XP compared](wdm-98-and-xp.md).

| Windows 98 SE behavior | Evidence | Handling |
| --- | --- | --- |
| Leaves it to the driver to refuse removal while a program has the device open | Microsoft, handling query-remove | Open programs are counted |
| Can send stop with no query first, on disable or a failed start | Microsoft, `IRP_MN_STOP_DEVICE` | Stop is accepted from any state |
| Exports only part of the remove-lock set | Oney, WDM appendix on stubs | Own request counter |
| Finds the driver through `DevLoader` and `NTMPDriver` | Oney, chapter 12 | Separate INF sections for 98 and NT |
| Maps the file exactly as it lies on disk | ES1969 Windows 98 SE port | Equal section and file alignment, checked |

Before adding hardware access, note two more findings from the ES1969 port:

- PCI configuration requests to the bus driver did not work on 98 SE. The port
  uses the PCI ports instead, and so does `drivers/wdm/radeon/pci_9x.c`.
- PortCls on 98 SE never ran the registered interrupt routine.

## Build and test

```sh
./build test-wdm            # rules, INF and image checks; no toolchain needed
./build smoke-wdm           # builds WHPWDM.SYS; pinned LLVM and Water needed
./build test-wdm-emulated   # optional; needs the "unicorn" Python package
```

The emulated test runs the finished `.SYS` on an emulated x86 CPU against a
small simulated kernel. It covers the Windows 98 and 2000 request orders, late
bus answers, relocation, leaks, and use after free. It is not Windows.

## First test on Windows

Use a disposable virtual machine with a snapshot. **Do not use the HP
Pavilion:** a kernel driver fault can stop the whole system.

1. Copy `WHPWDM.SYS` and `WHPWDM.INF` from `.build/llvm-native/whp-tests/`.
2. In Add New Hardware, choose the device by hand and point it to the INF.
3. In Device Manager, confirm the device has no problem code.
4. Disable it, enable it, then remove it. Restart and check again.

Three imported routines still need this test on 98 SE, because no Windows 98
source here lists them: `IoAttachDeviceToDeviceStack`, `IoDetachDevice` and
`PoCallDriver`. They are marked `[WDM]` in `ntoskrnl.def`.

## Sources

- [ES1969 Windows 98 SE WDM port](https://github.com/leecher1337/es1969/pull/7):
  `src/win98/README.md`, `build.sh`, `ntoskrnl.def` at `d383cd4`
- Microsoft: [IRP_MN_STOP_DEVICE](https://learn.microsoft.com/windows-hardware/drivers/kernel/irp-mn-stop-device)
- Microsoft: [Migrating to WDDM](https://learn.microsoft.com/windows-hardware/drivers/display/migrating-to-the-windows-vista-and-later-display-driver-model)
- Microsoft: [WDM versions](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/nf-wdm-ioiswdmversionavailable)
- OSR: [Windows 98 block drivers load through IOS](https://community.osr.com/discussion/35206/wdm-on-windows-98)
- Summit Soft: [USB drivers on Windows 98 must be WDM](http://www.summitsoftconsulting.com/WinDDHistory.htm)
- Walter Oney: [INF entries for Windows 98](https://www-user.tu-chemnitz.de/~heha/oney_wdm/ch12e.htm),
  [kernel routines missing from Windows 98](https://www-user.tu-chemnitz.de/~heha/oney_wdm/chaab.htm)
