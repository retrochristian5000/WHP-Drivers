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
- PCI BIOS configuration word read AX=B109h: initially the vendor, device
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
Apple Mach-O tools are not interchangeable. On non-x86 Linux, likewise
provide explicit x86 GNU tools if the native pair cannot target i386.
The assembly explicitly selects 16-bit instructions and the 386 ISA.
The shared flat linker layout requires the SYS header at offset zero,
COM entry at 100h, a single initialized code/data image, and a bounded
resident end including the private stack. It rejects nonempty .bss,
.data, other unexpected sections, unresolved relocations, later-CPU
instructions and an image extending into the final 256 bytes of the
segment. The build verifies actual ELF32 i386 input and exact output
length, not only the compiler/linker version banners. The existing
HOLLY2 character header and entry offsets are validated separately.
The old default linker silently discarded a synthetic 32-byte BSS;
this now fails before packaging.

OpenWatcom's 16-bit DOS C compiler and MZ linker are used separately for
WHPPROBE. A DOS SYS is not a normal MZ application or a Windows WDM
driver. GCC's [documented -m16 option](https://gcc.gnu.org/onlinedocs/gcc/x86-Options.html)
retains the 32-bit C ABI with 16-bit-mode encodings; it is not a drop-in
16-bit DOS driver compiler. A future C driver needs its own tested
strategy/interrupt far-return stubs, resident memory and segment model,
runtime initialization and request-packet ABI. The current assembler
route accepts no C runtime or implicit startup sections.

The build emits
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
The driver keeps a roughly 3.5 KiB resident image including a private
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

## Version 2 PCIe discovery

The same IOCTL input request returns the original 24-byte version 1
record when the supplied buffer is 24–247 bytes, or a 248-byte version
2 record for a buffer of at least 248 bytes. The current HOLLYQ client
requests v2 and accepts v1 drivers. The same common 24-byte prefix has
version=2 and size=248 for v2.

Version 2 records the PCI BIOS 3.0 support byte CH when the BIOS
identifies itself as 3.0 or newer. It does not use CH from older
firmware. A 3.0+ BIOS without bit 0 is not used for conventional reads.
Matching the APU or LPC independently enables scanning its documented
bus 0 bridge functions: APU 02.0–08.0 (1022:1707–170D) and FCH
15.0–15.3 (1022:43A0–43A3). No other slots or devices are assumed.
Each exact PCI ID also requires PCI bridge class 0604 and a type-1
header before interpreting bus numbers or the advertised standard
capability chain. Malformed pointers, duplicate PCIe capabilities,
cycles, and read errors do not yield link evidence. The link register
group is interpreted only for a nonzero PCIe capability version and a
link-bearing device type. DLL Active is reported as unknown unless
Link Capabilities bit 20 is set.

The [PCI Firmware Specification rev. 3.0 §§2.5.2, 2.7.2–2.7.5](https://studylib.net/doc/28357861/pcifw-r3-0-updated-2-)
also defines BIOS extended configuration DWORD read, INT 1Ah AX=B10Ah,
with DI bit 15 set for offsets >= 100h. The driver attempts only
DI=8100h, the first extended capability header, on a matched port with
valid PCIe link registers and BIOS >=3.0 advertising CH bit 1.
That bit denotes POST-time support: after POST the firmware may reject
the call. This is recorded as attempted but unavailable. A successful
return is raw evidence, not proof of a valid extended capability list.
No extended access is attempted through BIOS 2.x, no conventional
offset substitution is made, and no ECAM or configuration writes
occur.

| v2 offset | Size | Meaning |
| --- | --- | --- |
| 24 | 1 | PCI BIOS support CH (FF for pre-3.0 or unavailable) |
| 25 | 1 | port record count (11) |
| 26 | 1 | record byte size (20) |
| 27 | 1 | reserved, zero |
| 28 | 220 | eleven fixed records in order APU 02.0–08.0, FCH 15.0–15.3 |

Each port record:

| Offset | Size | Meaning |
| --- | --- | --- |
| 0 | 1 | PCI devfn (device << 3 \| function), bus 0 |
| 1 | 1 | validity flags (below) |
| 2 | 6 | observed vendor, device and class/subclass words; FFFF if unread |
| 8 | 3 | primary, secondary, subordinate bus bytes; FF if unread |
| 11 | 1 | PCIe capability offset (0 if not found in a completed chain) |
| 12 | 2 | raw Link Status |
| 14 | 2 | high word of Link Capabilities |
| 16 | 4 | raw extended header at 100h (FFFFFFFF if unread) |

Flags: bit 0 complete identity; bit 1 exact ID/BDF, class and header;
bit 2 bus register bytes read; bit 3 complete advertised standard
capability list; bit 4 complete Link register evidence; bit 5 DLL
Active reporting supported; bit 6 extended read attempted; bit 7
extended read returned successfully. Unset bits mean unavailable,
not necessarily absent hardware. All values remain boot-time
snapshots, not current link state or physical slot proof.

## Validation boundary

Run `python3 tests/test_dos_flat.py` to exercise the compiler/linker
boundary, including malformed targets, unsupported opcodes, incorrect
origins, missing resident end, BSS and relocated COM addresses.
The test runs the actual assembled 16-bit driver and COM client under
Unicorn with simulated DOS request packets and PCI BIOS calls. It
checks header and strategy/interrupt returns, register/stack
preservation, BIOS signature, exact chipset pairs, partial reads,
IOCTL length and segment-boundary checks, all eleven exact bridge pairs,
malformed chains, version-gated extended reads/firmware refusal, write
refusal and both client ABI versions. It is not an MS-DOS boot test or a physical-device test.
The dedicated workflow produces both source-built files as a separate
artifact so the existing WHPPROBE package does not change.

Future board identification needs independently validated SMBIOS or
firmware identity. General endpoint enumeration, ACPI MCFG/ECAM access, DMA
ownership and endpoint drivers remain separate work; no raw PCIe
configuration writes are enabled.
