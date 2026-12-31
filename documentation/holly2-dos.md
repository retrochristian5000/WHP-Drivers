# Holly2 MS-DOS platform driver (experimental, read-only)

`HOLLY2.SYS` is a 386+ real-mode DOS character device, independent of
Windows WDM and NDIS. `HOLLYQ.COM` is its ordinary DOS query client.
It is neither a replacement for PCI.VXD nor an Ethernet, storage, USB,
audio, display or generic PCIe endpoint driver. No physical HP has been
tested. The driver does not change bus numbers, BARs, IRQs, DMA,
PCI configuration, firmware or disk contents, and it never calls DOS
from inside its device entry points.

The HP Pavilion p6-2310 US configuration is documented in the
[HP hardware datasheet](https://images-na.ssl-images-amazon.com/images/G/15/electronics/detail-page/B009O6TU8Y.pdf#page=2).
The A4-3420 Family 12h root complex and Hudson-family LPC interface
provide a conservative **chipset** fingerprint:

- PCI BIOS installation check INT 1Ah AX=B101h: carry clear, AH=0 and
  full EDX signature `PCI `; save BIOS version and last bus.
- PCI BIOS configuration word read AX=B109h: only the vendor, device
  and class/subclass words of bus 0 device 0 function 0 (1022:1705,
  class 0600) and bus 0 device 14h function 3 (1022:780E, class 0601).
  Failed or absent functions produce unknown fields, never a false match.
- Both matches are necessary for a candidate designation; they do not
  identify the specific A55 board, prove a physical slot or certify a
  driver. Other Family 12h/Hudson platforms can also match.

Sources: [AMD Family 12h BKDG 41131 rev. 3.02, Table 71](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/programmer-references/12h_bkdg_pub.pdf#page=216),
[AMD Bolton FCH BIOS guide 51205](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/programmer-references/51205_Bolton_FCH_BIOS_Dev_Guide.pdf)
(later-family corroboration, not proof of A55-specific registers),
[Microsoft MS-DOS 3.3 Programmer's Reference, chapter 2](https://www.pcjs.org/documents/books/mspl13/msdos/dosref33/)
and [PCI BIOS word-read contract](https://fd.lod.bz/rbil/interrup/bios_expansion/1ab109.html).

## Build and use

```sh
sh ./tools/dos/build_holly2.sh
```

Linux uses the explicit GNU as/ld ELF seed; on macOS set `WHP_DOS_AS`
and `WHP_DOS_LD` to the selected x86 ELF GNU Binutils executables.
Apple Mach-O tools are not interchangeable. The build emits
`.build/holly2-dos/HOLLY2.SYS` and `HOLLYQ.COM` from source;
it never downloads a DOS driver or modifies CONFIG.SYS.

For a disposable real-mode DOS test environment only, copy both to
the boot medium and add a line to that environment's CONFIG.SYS:

```text
DEVICE=C:\HOLLY2.SYS
```

After reboot, run `HOLLYQ`. Remove that line to unload on the next
boot. Do not test this experimental driver on the only bootable media.
A missing PCI BIOS is reported as unavailable, not a fatal boot error.
The driver keeps a roughly 2.7 KiB resident image including a private
2 KiB stack for BIOS calls; it takes one INIT snapshot and does not
rescan after startup. Use WHPPROBE for a detailed live read-only scan.

## Version 1 IOCTL contract

Open character device `WHPHLY2` read-only, check character-device
status with DOS INT 21h AX=4400h, then request 24 bytes using AX=4402h.
All multibyte values are little endian. Short buffers or segment wrap
are rejected; ordinary reads return EOF and writes are rejected.

| Offset | Size | Meaning |
| --- | --- | --- |
| 0 | 4 | ASCII HLY2 |
| 4 | 1 | ABI version 1 |
| 5 | 1 | record size 24 |
| 6 | 1 | bit 0 PCI BIOS valid; bit 1 APU header read; bit 2 LPC header read; bit 3 both chipset identities match |
| 7 | 1 | last PCI BIOS bus, FF if unavailable |
| 8 | 2 | PCI BIOS version, FFFF if unavailable |
| 10 | 6 | root vendor, device, class/subclass words |
| 16 | 6 | LPC vendor, device, class/subclass words |
| 22 | 2 | reserved, zero |

A failed function read sets all its three words to FFFF and clears the
corresponding validity bit. The client displays the raw IDs and
separately labels a candidate match rather than claiming exact board
identity. The ordinary device stream has no input or output semantics.

## Validation boundary

The test runs the actual assembled 16-bit driver and COM client under
Unicorn with simulated DOS request packets and PCI BIOS calls. It
checks header and strategy/interrupt returns, register/stack
preservation, BIOS signature, exact chipset pairs, partial reads,
IOCTL length and segment-boundary checks, write refusal and client
failure paths. It is not an MS-DOS boot test or a physical-device test.
The dedicated workflow produces both source-built files as a separate
artifact so the existing WHPPROBE package does not change.

Future board identification needs independently validated SMBIOS or
firmware identity. Endpoint enumeration, ACPI MCFG/ECAM access, DMA
ownership and endpoint drivers remain separate work; no raw PCIe
configuration writes are enabled.
