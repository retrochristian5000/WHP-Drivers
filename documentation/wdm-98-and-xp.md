# WDM: Windows 98 SE and Windows XP compared

One WDM source can serve both systems, but each one forgives mistakes that the
other does not. This page lists the differences that matter to the
[skeleton](wdm-skeleton.md) and the [Radeon register reader](wdm-radeon.md).

**Status (2026-12-31):** taken from documentation and checked in simulation.
**Neither system has loaded our drivers yet.** "98 SE" below also covers Me,
and "XP" also covers Windows 2000, unless a row says otherwise.

## Flaws this comparison found

All four were in our drivers until today.

| Flaw | Hurts on | Now |
| --- | --- | --- |
| No access rule was set for the register reader | XP | The setup file allows only the system and administrators |
| Removal was accepted while a program had the device open | 98 SE | The driver counts open programs and refuses |
| The 98 SE file would also have run on XP | XP, two cores | Each file checks the WDM version and refuses the wrong family |
| The program name outlived a stop or a surprise removal | Both | The name exists only while the device is started |

## What XP allows but 98 SE does not

| Topic | 98 SE | Our rule |
| --- | --- | --- |
| Asking the bus driver for PCI settings | Not carried out | Use the PCI ports there |
| Importing newer kernel routines | The driver does not load | Import only what the `.def` files list |
| Link names under `\??` | Not recognized | Use `\DosDevices`, which works on both |
| Open programs during removal | Not tracked by Windows | Count them in the driver |
| Waiting in the kernel for a program to act | Hangs Windows | Never wait for a program to close |

## What 98 SE allows but XP does not

| Topic | XP | Our rule |
| --- | --- | --- |
| Forgetting `PoStartNextPowerIrp` | Power requests get stuck; 98 SE ignores the call | Always call it, before passing the request on |
| Setting `DO_POWER_PAGABLE` freely | Must match the drivers below | Copy the lower driver's flag |
| Using the PCI ports with interrupts off | Not safe: another core can use them too | Use `HalGetBusDataByOffset` there |

## Same request, different meaning

| Event | 98 SE sends | XP sends |
| --- | --- | --- |
| Device disabled by the user | Stop | Query-remove, then remove |
| Device gone without warning | Remove only | Surprise removal, then remove once programs let go |
| Start failed | Stop | Remove |
| Resources moved | Query-stop, stop, start | The same |

So a driver must treat **stop** as "the user may be finished with me", hide its
name and refuse work, and must treat **remove** as possible at any moment.

## What this means for the 3D engine

The next step is to run the 3D start-up from a WDM driver. Two rules come from
this comparison:

- **Long waits.** The start-up waits up to 15 milliseconds. Microsoft asks
  drivers to keep busy-waits under about 50 microseconds, so the WDM version
  has to let other work run during the longer ones.
- **Video memory must be mapped one way only.** If the display driver and ours
  map the same memory with different caching, the result is undefined. On XP
  the safest first test is therefore with the plain VGA driver.

## Tests

`./build test-wdm-emulated` plays both orders of events against the finished
files, and five WDM versions against the version check. The files from before
this change fail four of its checks. `./build test-wdm-wine` installs the XP
file under Wine, access rule included, but Wine does not enforce that rule.

## Sources

- ES1969 Windows 98 SE port: [PCI requests are not carried out](https://github.com/leecher1337/es1969/pull/7)
- Microsoft: [Caching types](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/ne-wdm-_memory_caching_type)
- Microsoft: [Differences in WDM versions](https://learn.microsoft.com/windows-hardware/drivers/kernel/differences-in-wdm-versions)
- Microsoft: [Handling query-remove](https://learn.microsoft.com/windows-hardware/drivers/kernel/handling-an-irp-mn-query-remove-device-request)
- Microsoft: [KeStallExecutionProcessor](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/nf-wdm-kestallexecutionprocessor)
- Microsoft: [Power flags](https://learn.microsoft.com/windows-hardware/drivers/kernel/setting-device-object-flags-for-power-management) and [PoStartNextPowerIrp](https://learn.microsoft.com/windows-hardware/drivers/kernel/calling-postartnextpowerirp)
- Microsoft: [Secure device installations](https://learn.microsoft.com/windows-hardware/drivers/install/creating-secure-device-installations)
- Microsoft: [Stop requests](https://learn.microsoft.com/windows-hardware/drivers/kernel/irp-mn-stop-device)
- Microsoft: [Symbolic links and surprise removal](https://learn.microsoft.com/archive/blogs/doronh/how-should-i-handle-symbolic-links-and-irp_mn_surprise_removal)
- Microsoft: [WDM version numbers](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/nf-wdm-ioiswdmversionavailable)
- Microsoft: [When remove requests are sent](https://learn.microsoft.com/windows-hardware/drivers/kernel/understanding-when-remove-irps-are-issued)
- Microsoft: [Windows Me, 98 and 95 use one processor](https://ftp.zx.net.nz/pub/archive/ftp.microsoft.com/MISC/KB/en-us/193/645.HTM), article 193645 (archived copy)
- Walter Oney: Windows 98 notes on [names](https://www-user.tu-chemnitz.de/~heha/oney_wdm/ch02e.htm), [Plug and Play](https://www-user.tu-chemnitz.de/~heha/oney_wdm/ch06f.htm) and [power](https://www-user.tu-chemnitz.de/~heha/oney_wdm/ch08e.htm)
