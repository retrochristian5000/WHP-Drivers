# WHP-Drivers — WHPPROBE DOS BIOS, PCI and memory diagnostics

This document preserves detailed research moved from the root README. Commands and relative source paths in code blocks are relative to the **repository root**. See [the project overview](../README.md) for the shortest supported entry points.

### DOS system probe: PCI/PCIe and legacy BIOS resources (2026-11-18)

**Tool name:** `WHPPROBE.EXE` (8.3-compatible). The program remains a
single, read-only DOS MZ executable with separate PCI and BIOS legacy
probe paths. The original `WHPPCI.EXE` is no longer generated,
but existing saved `dos-pci` profiles and `./build dos-pci-build`
are accepted as compatibility aliases. The canonical new
profile/command is `dos-probe` / `./build dos-probe-build`.
The generated artifacts retain the existing
`.build/dos-pci/` directory, avoiding a duplicate build tree.
Previously built `WHPPCI.EXE` files in that folder are historical
artifacts, not aliases for the current executable; the build does not
silently delete them.

#### Shared probe core — DOS stays DOS-bound

The DOS probe and macOS observer share **only**
`tools/probe/probe_scope.{h,c}`, a C89-compatible reporting
function describing the evidence source and its limitations.
A DOS report now begins with a common `WHP probe platform=dos`
scope line, explicitly stating that USB **peripherals** were not
enumerated. This changes the report *preamble*, not its original
BIOS/PCI observations, menu options or data collection.

All 16-bit OpenWatcom, BIOS interrupt, BDA, PCI BIOS and DOS
console logic remains in `tools/dos/`. The main DOS build
links the shared pure-C module as a 16-bit DOS object and still
produces `WHPPROBE.EXE`; it does not link IOKit or CUPS.
On macOS, the same source compiles into its native
`mfc290c-probe` process, without any DOS headers or runtime.

The portable `./build test-probe-scope` regression checks all
three scope reports (DOS, macOS USB, macOS architecture-only) and
rejects unknown scope values. It runs from both existing DOS-menu
and Brother MFC-290C host regression paths. Passing host tests
cannot substitute for an actual DOS MZ link or DOS execution;
the separate DOS CI workflow verifies linking and packaging.

#### DOS APIs and native macOS replacements

The macOS system companion is run through
`./build.sh probe-system-macos`. It reports Darwin's kernel
release using `uname()`, installed physical RAM using
`sysctlbyname("hw.memsize")`, and published `IOPCIDevice`
and `IOSerialBSDClient` service counts using IOKit.
These are **native observations**, not substitute values
for DOS INT 12h's conventional-memory boundary, the
INT 11h BIOS equipment word, or the INT 1Ah PCI BIOS
configuration-space reads. A zero IOKit service count
does not establish that no corresponding hardware exists.

The DOS tool continues using BIOS, the BDA, the DOS
video/menu APIs and OpenWatcom 16-bit addressing. Neither
macOS tool has a DOS BIOS dependency. The generic Mac
tool reports no USB peripheral enumeration; the Brother
tool still handles its own read-only USB-device registry
inspection. The two executables are separate.

See the [per-API compatibility map](probe-api-portability.md)
for supported replacements, non-equivalences, safety limits
and validation gates.

#### GitHub Actions DOS source build and archives

The separate [DOS source-build workflow](../.github/workflows/dos-probe-build.yml)
checks out the pinned OpenWatcom gitlink, bootstraps its 16-bit compiler,
runs the host-only DOS regressions, builds `WHPPROBE.EXE` using the existing
`dos-probe-build` target, and verifies its MZ structure. It publishes
`WHPPROBE-<commit12>.tgz` and `WHPPROBE-<commit12>.zip` in one short-lived
GitHub Actions artifact and, for successful WHPPROBE builds on main, an
immutable-by-policy GitHub prerelease. Both formats include the identical 16-bit
`WHPPROBE.EXE`, DOS-compatible `README.TXT`, and `BUILD.TXT` with the
exact repository and OpenWatcom commit IDs and executable SHA-256, plus
the project license in `LICENSE.TXT`.
`SHA256SUMS` accompanies the two archives outside them. The `.tgz`
suffix is the conventional shorter form of `.tar.gz`.

Download published packages from the [repository Releases](https://github.com/retrochristian5000/WHP-Drivers/releases)
page. Each release tag is `whpprobe-<full source SHA>`; the two archives
and SHA256SUMS are released together after independent validation of
archive membership, checksums, MZ structure, source/Watcom pins and
license text. No binary is committed to main and CI does not rebuild the
executable for publication. The release job uses only the artifact from
the same workflow run; its job-scoped token may write release contents,
while ordinary build steps remain read-only. Reruns verify existing
assets, complete matching partial drafts and refuse to overwrite a
published artifact or move a tag. The releases are experimental
prereleases, not stable driver installations. A later unrelated display
test failure cannot invalidate an already validated WHPPROBE archive.
Cancelled runs do not publish.

#### Incremental CI toolchain reuse

The DOS workflow restores an **exact-match OpenWatcom release cache** when
available. Its key includes the pinned OpenWatcom commit, Ubuntu runner
OS/architecture, host Clang fingerprint, and an explicit cache-format version.
Only the Linux 64-bit OpenWatcom release tools (`rel/binl64`), headers
(`rel/h`) and 16-bit libraries (`rel/lib286`) are cached. On a miss,
the existing two-stage source bootstrap runs as before. The cache is saved
only after real `WHPPROBE.EXE` compilation, linking and MZ verification
succeed. There is no partial-key restore of potentially incompatible binaries.

Each CI run still verifies the exact pinned source checkout, checks the
restored native tools, reruns host regressions, rebuilds `WHPPROBE.EXE`
from current source, and verifies and packages the newly produced image.
Cached compiler artifacts are **not** proof of a functioning DOS executable
or actual hardware behavior. A cache miss or eviction means a fresh
bootstrap; a cache hit with missing or invalid tools fails the job rather
than silently using an unverified replacement. Caches are only a CI
optimization and may incur storage/transfer overhead.

#### CI capacity planning and measurement (2026-11-21)

Both the OpenWatcom fork and WHP-Drivers are public repositories. GitHub
currently provides free standard hosted-runner time for public repositories,
but **not unlimited CPU, disk, concurrency or storage**. The Ubuntu 24.04
public runner provides 4 vCPUs, 16 GB RAM and 14 GB SSD. GitHub-hosted jobs
have a platform limit of 6 hours; this DOS workflow imposes a tighter
120-minute limit. GitHub's included repository cache is 10 GB, and caches
untouched for more than 7 days may be evicted. The DOS packages use a
7-day artifact retention setting. Account/organization concurrency and
storage policies remain independent limits. Do not raise paid storage
limits or switch to larger paid runners without a measured need.

The workflow records its starting runner capacity and adds an always-run
diagnostic summary of cache-hit status, ending disk/memory snapshots and
the sizes of cached OpenWatcom release components and DOS outputs. The
report adds **no compiler build**. Snapshot memory is not peak RSS, and
these diagnostics do not measure actual wall-clock time per build stage.
Use Actions job/step timings and successful *uncached versus cached*
runs before setting smaller timeouts or parallelism. A successful mock
test does not prove that a complete OpenWatcom bootstrap fits the runner.

Current workflow budgets:
- OpenWatcom mock bootstrap regressions: 3 minutes.
- WHP-Drivers frontend/host regressions: 6 minutes.
- Source-built or cached OpenWatcom plus DOS link/packages: 120 minutes.
- Avoid caching DOS EXEs, object files and archives; rebuild/verify them
  from their pinned inputs. Keep source checkout and compiler identities
  explicit when comparing runs.

References: [GitHub Actions limits](https://docs.github.com/en/actions/reference/limits),
[hosted runner resources](https://docs.github.com/en/actions/reference/runners/github-hosted-runners),
[dependency-cache policy](https://docs.github.com/en/actions/reference/workflows-and-actions/dependency-caching).

The built-in packager uses Python standard-library TAR/GZIP/ZIP writers;
it refuses invalid MZ binaries and symlinked executable inputs and uses
stable archive metadata. Run its synthetic regression without any compiler:
`./build test-dos-packages`. Packaging tests do **not** prove successful
OpenWatcom linking or DOS execution. CI runs linked functions in a simulated 16-bit BIOS/DOS environment; it
never installs the executable on the host. Real DOS boot and physical
hardware remain untested.

#### COM1-COM4 serial-port evidence

The default batch report (`WHPPROBE /R`) and legacy BIOS menu list all
four standard COM address slots from the BIOS Data Area (0040:0000-0006).
The INT 11h equipment serial count and nonzero BDA addresses are separate
firmware observations. The probe flags disagreements and duplicate address
assignments without claiming that a working UART is present.

To explicitly request BIOS serial status, use `WHPPROBE /S` or press
**S** in menu section 2. For plausible, unique BDA bases, this uses
INT 14h AH=03h to read the BIOS line and modem status; it never initializes
the UART, sends data, receives data or writes directly to serial I/O ports.
BIOS status reads may acknowledge latched UART bits, so avoid this
optional operation during active serial communications. A response does
not prove functional hardware or an attached serial device.

The standard PCI report additionally flags PCI class 07:00 serial and
07:02 multiport controller candidates. PCI functions are not silently
assigned COM numbers. USB serial adapters, ISA PnP, PCI driver mapping
and live interrupt/baud/loopback checks are not yet supported; an empty
BDA entry does not prove the corresponding hardware is absent.

#### ISA and legacy PC-compatible probing

The first ISA-related stage uses two independent, read-only mechanisms:

- **BIOS `INT 11h`** equipment word: BIOS-reported serial/parallel
  counts, floppy count, mathematics coprocessor flag, game-port bit,
  and initial video-mode code. Values are historical flags, may be
  absent or stale on newer systems, and are not a definitive hardware
  inventory.
- **BIOS Data Area `0040:0000`**: four 16-bit COM base-address
  fields at offsets `00h`–`06h`; three LPT base-address fields
  at `08h`–`0Ch`. Zero is reported as no firmware address,
  not as proof of no serial/parallel hardware. The executable reads
  those words using real-mode Watcom `MK_FP`; it never accesses the
  listed I/O ports.
- **PCI bridge class `06:01`**: displays ISA-compatible or LPC
  bridge *candidates* when visible via PCI BIOS, without assuming
  that a physical ISA slot exists or that the bridge routes a
  particular legacy address. This is distinct from a type-1 PCI
  bridge (class `06:04`).

The BIOS legacy section runs **before** the optional PCI BIOS preflight,
so an absent `INT 1Ah` PCI BIOS does not erase those observations.
The existing nonzero exit code **2** still reports PCI BIOS
unavailability, meaning the combined scan was **incomplete**, rather
than indicating absence of every bus. Existing PCIe, USB, storage,
Radeon/Realtek and bridge decoders remain read-only.

**Not yet implemented:** ISA Plug and Play BIOS node enumeration,
CSN/resource isolation, direct 8237 DMA/8259 PIC/8042 probes, EISA
slot configuration, PCMCIA, ACPI tables, SMBus transactions and
verified physical slot/card identification. Never try ISA cards
by writing to unassigned ports or by assuming fixed IRQ/DMA values:
these actions can collide with integrated southbridge functions.
Real-mode Windows 95 DOS and pure MS-DOS may expose different firmware
services; neither a BIOS resource flag nor a PCI function guarantees
a working Windows driver.

Use host-only synthetic tests and the shared profile:

```sh
./build test-dos-legacy-bios
WHP_DRIVER_PROFILE=dos-probe ./build.sh test-fast
./build.sh test-menuconfig
```

Evidence: BIOS equipment list and BDA mapping are documented in
[Ralf Brown's Interrupt List](https://www.delorie.com/djgpp/doc/rbinter/it/26/2.html)
and its [BIOS data segment layout](https://dose.0wnz.at/ng/rbrown/ng19b2.php);
Watcom's [`MK_FP` interface](https://openwatcom.github.io/open-watcom-v2-wikidocs/cpguide.html)
is confined to the low-memory BIOS Data Area in the DOS-specific
entrypoint. Pure decoding in `tools/dos/legacy_bios.[ch]` is
host-testable without Watcom or a physical ISA device.

A **separate 16-bit real-mode MS-DOS target** now provides a bridge
between our portable PCI decoders and a machine's firmware. It is
`tools/dos/whpprobe.c`, linked as `WHPPROBE.EXE` using the explicitly
selected, pinned OpenWatcom 16-bit DOS compiler and DOS runtime.
It is **not** a TSR, DOS device driver, PCI.VXD replacement, NIC
miniport or chipset initialization code.
The DOS linker reserves an explicit 8 KiB conventional-memory stack
for the C runtime and BIOS calls; that footprint is a deliberate cost.

#### DOS kernel version and API boundary (6.22 / 7.00 / 7.10)

WHPPROBE records the reported version and OEM byte (INT 21h, AX=3000h)
separately from the validated AX=3306h result. Both version numbers can
be affected by SETVER on DR-derived kernels. Neither identifies the vendor.

The probe calls AX=4452h with carry set. A clear carry, a single-user or
multiuser type (ignoring CP/Net), and a BDOS ID in 63h..7Fh give a DR-DOS
family indication even if the OEM byte says IBM or Microsoft. The probe
prints raw AX because several releases share a BDOS code. SETVER can also
mask this query. OEM bytes EEh/EFh and FDh alone are only hints for
DR-DOS/Novell and FreeDOS respectively. Byte 00h is ambiguous.

Only OEM 02h or FFh without a recognized DR response retains the numeric
MS-DOS reference profile. This conservative filter can omit genuine OEM
editions. Missing or invalid AX=3306h results stay unverified. See
[RBIL 3000h](https://fd.lod.bz/rbil/interrup/dos_kernel/2130.html),
[3306h](https://fd.lod.bz/rbil/interrup/dos_kernel/213306.html) and
[4452h](https://fd.lod.bz/rbil/interrup/other_os/214452.html).
The pure-C logic in `tools/dos/dos_version.[ch]` is covered by synthetic
register samples in `tests/dos-version.c`.

Keep three historical boundaries distinct:

- **MS-DOS 6.22**: FAT12/FAT16 and conventional 8.3 filename APIs;
  no native FAT32 or Win9x `71xxh` long-filename services.
- **MS-DOS 7.00**: Windows 95 RTM / SP1 real-mode kernel; do not
  assume the later FAT32 functions of Windows 95 OSR2.
- **MS-DOS 7.10**: Windows 95 OSR2 / Windows 98 real-mode kernel,
  with FAT32 extensions; `INT 21h, AX=73xxh` support must still
  be checked per service. The Windows DOS prompt and true MS-DOS
  mode are different environments. `71xxh` long-filename calls
  can be supplied by the running Windows IFSMgr and must be
  feature-probed (unsupported `AX=7100h`), not inferred from 7.10.

These are version profiles, **not proof of Microsoft OEM identity**.
DOS 8.00 / Windows Me and alternative DOS kernels remain separate.
No new FAT32, long-filename, disk-write or device-init calls were
added to the PCI utility; it still uses read-only `INT 1Ah` PCI
BIOS services regardless of DOS version. This is diagnostic
instrumentation, not a claim that PCIe, HDA or the RTL8111E work.

```sh
./build test-dos-version                  # host-only; no DOS interrupt
WHP_DRIVER_PROFILE=dos-probe ./build.sh test-fast
```

#### DOS PCIe memory preflight (read-only)

`WHPPROBE.EXE` can discover PCIe endpoints via firmware's **standard**
PCI configuration space but **does not provide a protected-mode driver
or access to their memory-mapped registers**. The new
`drivers/bus/pci95/pci_dos_memory.[ch]` logic inspects BAR base
addresses and type-1 bridge memory windows already returned by the
PCI BIOS. It never probes BAR sizes by writing all-ones values,
reconfigures bridges, enables bus mastering, allocates DMA memory,
maps physical addresses, or reads/writes PCIe MMIO.

The DOS executable also calls **BIOS INT 12h** to report the installed
conventional-memory upper boundary. This is *not* a measurement of
free memory, UMB availability, XMS, EMS, or the physical e820 map.
Warnings distinguish **where a BAR begins** from whether an entire
BAR aperture actually overlaps RAM: the size is unknown without
additional trusted resource information. The bridge audit uses actual
base/limit registers and PCI Command.Memory Space Enable to distinguish
declared windows from active decoding. A potential collision is a
diagnostic clue, not proof of corruption.

- I/O BARs within and beyond the x86 16-bit I/O-port addressing range
  are distinguished; no port I/O is performed.
- 32-bit and 64-bit MMIO BARs retain full base addresses.
- Bases below the BIOS conventional-memory bound receive a warning.
  Bases in the remaining low 1 MiB are flagged as legacy-address
  candidates; neither implies the firmware necessarily maps RAM there.
- Above-1-MiB MMIO requires a deliberate physical mapping mechanism,
  not a cast to a real-mode far pointer. Addresses above 4 GiB require
  additional address-width and mapping support.
- Bridge memory windows are checked for low-memory ranges, address
  ranges crossing 4 GiB, and inactive memory decoding. The decoder
  does not claim that a reported bridge window's range is currently
  accessible from DOS.

The existing `WHPPROBE.EXE` MZ image reserves an 8-KiB stack.
Ralf Brown's Interrupt List notes that a PCI BIOS `INT 1Ah, AX=B109h`
read can consume up to **1,024 bytes** of stack; the real-mode runtime,
compiler-generated frames and any resident software must still be
validated in an actual DOS guest. This work neither shrinks the stack
nor adds a memory allocator or a speculative VCPI/DPMI mode switch.

Use the light host-only checks:

```sh
./build test-pci-dos-memory
WHP_DRIVER_PROFILE=dos-probe ./build.sh test-fast
```

**Boundary:** PCI BIOS `B109h` reads only standard configuration
offsets `00h`–`FFh` in this tool, not PCIe extended configuration.
The BIOS might omit legacy PCI BIOS support even when PCIe hardware is
present. MS-DOS 6.22 and DOS 7.10 use the same *BIOS diagnostic*
interface here; their different filesystem APIs are independent.
Driver-level PCIe support still needs a verified mapping model,
resource ownership, IRQ handling and safe DMA bounce/translation
policies before any live hardware writes.

Sources:
- Ralf Brown, PCI BIOS read-configuration-word contract and stack note:
  https://fd.lod.bz/rbil/interrup/bios_expansion/1ab109.html
- PCI bridge memory register layout:
  https://sources.debian.org/src/seabios/0.5.1-3/src/pci_regs.h
- Windows PCIe extended configuration-space distinction:
  https://learn.microsoft.com/en-us/windows-hardware/drivers/pci/accessing-pci-device-configuration-space

The utility checks the historical PCI BIOS installation function
`INT 1Ah, AX=B101h` and uses the **read-only** configuration-word
function `AX=B109h` to enumerate functions up through the BIOS-reported
last PCI bus. It reconstructs standard PCI configuration snapshots in
little-endian order and reuses the existing type-1 bridge and RTL8111E
identity parsers. It prints host bridge identities, PCI-to-PCI bridge
primary/secondary/subordinate bus numbers and declared resource
windows, and `10EC:8168` Ethernet-family endpoint evidence. PCIe
standard capability offsets are checked when the firmware supports
the full standard 256-byte configuration range. No direct config I/O
ports (CF8/CFC), bus-number or BAR writes, DMA, MMIO, interrupt
initialization or device installation are performed. The 16-bit
installation preflight sees only the lower half of the 32-bit PCI BIOS
signature, along with firmware status and version: it does not
authenticate firmware. The full PCIe **extended** 4096-byte
configuration space is not examined.

**Why DOS first?** Testing from Windows 95's **Restart in MS-DOS Mode**
can show whether the firmware exposes the NIC and its upstream bridges
independently of Windows 95 protected-mode PCI.VXD and NDIS. A DOS
prompt *inside* a running Windows 95 desktop is not equivalent.
A DOSBox guest examines the emulator's virtual firmware and PCI bus,
not the physical Pavilion.
Windows 95 can also run some real-mode NDIS 2 network adapter drivers
through `NDIS2SUP.VXD`, but that compatibility path has its own
conventional-memory, mode-transition and configuration costs. It is
**not** equivalent to an NDIS 3.1 RTL8111E miniport and does not make
an unenumerated PCIe controller automatically usable.
 A PCI BIOS failure does not prove there
is no PCIe hardware: a firmware implementation may omit this legacy
interface. Successful DOS visibility also does not establish that
Windows 95 RTM enumerates the device or has working IRQ/resource routing.

To test the host-side decoder and format regressions **without**
OpenWatcom or LLVM:

```sh
WHP_DRIVER_PROFILE=dos-probe ./build.sh test-fast
./build test-pci95-bios-read
./build test-dos-mz
```

To build the **DOS MZ executable** after preparing the pinned
OpenWatcom source and compiler (see the existing independent
`bootstrap-watcom` section):

```sh
./build.sh bootstrap-watcom            # explicit, potentially costly
WHP_DRIVER_PROFILE=dos-probe ./build.sh plan
WHP_DRIVER_PROFILE=dos-probe ./build.sh incremental
# generated: .build/dos-pci/WHPPROBE.EXE
./build.sh clean-dos-probe              # cleans only DOS output artifacts
```

#### Reviewing interrupt stacks in CONFIG.SYS

Run `WHPPROBE /STACKS` (or `--stacks`) or press **T** in the DOS version
and memory submenu. DOS function [INT 21h AX=3305h](https://fd.lod.bz/rbil/interrup/dos_kernel/213305.html)
identifies the boot drive. If that fails, supply a path such as
`WHPPROBE /STACKS A:\CONFIG.SYS`. A supplied file is evaluated against
the running DOS profile. The command opens the file read-only. No memory
manager is required. General hardware reports do not open CONFIG.SYS.

The scan shows line numbers and normalized STACKS or STACKSHIGH pairs.
It cannot measure interrupt nesting, verify which file was loaded or
detect commands skipped at boot. Sections, INCLUDE, conditional markers
and multiple directives suppress advice. Up to eight matches are shown.
DOS Ctrl-Z ends input. A read error, NUL, line over 255 bytes or input
over 65,535 bytes stops the scan without advice.

Only the refined MS-DOS 6.22, 7.00 and 7.10 profiles receive MS-DOS
guidance. A DR-DOS or FreeDOS hint suppresses it. Check STACKSHIGH
separately on 6.22. With STACKS=0,0 DOS interrupt stack switching is
disabled. For enabled stacks the reference range is 8–64 stacks of
32–512 bytes. The byte estimate excludes management overhead.

Keep a stable configuration. For a DOS **Internal Stack Overflow**, back
up the startup file and test one change at a time. Moving from
`STACKS=9,128` to `STACKS=9,256` adds 1,152 bytes of stack storage.
The suggested trial preserves higher counts. At 256 bytes or more,
check drivers and resident software before increasing storage. This
report concerns DOS hardware interrupt stacks. WHPPROBE's executable
stack and Windows virtual memory manager stack pages are separate.

See the [MS-DOS 6.22 STACKS reference](https://freedos.link/OS/Using_MS-DOS_622.pdf#page=949)
and [Microsoft KB Q82774](https://jeffpar.github.io/kbarchive/kb/082/Q82774/).
Run `./build test-dos-stacks` for the host fixtures. The DOS workflow
also checks boot-drive replies in the linked executable.

#### Reviewing disk buffers in CONFIG.SYS

Use `WHPPROBE /BUFFERS`, `WHPPROBE --buffers` or **B** on the DOS version
and memory screen. Supply a path such as `WHPPROBE /BUFFERS A:\CONFIG.SYS`
to inspect a specific file. Both reports use the same read-only boot-drive
lookup, input limits and DOS profile checks. Neither requires a memory manager.

For MS-DOS, `BUFFERS=n[,m]` requests 1–99 primary disk buffers. The optional
secondary count ranges from 0 to 8 and defaults to zero. A trailing comma
without a value is flagged for review. The DOS 7 profiles also recognize
`BUFFERSHIGH` as an upper memory request. Placement depends on the boot.
The scan does not verify which cache drivers are running.

For MS-DOS 6.22, `BUFFERS=20,2` gives an estimate of 10,640 bytes for the
20 primary buffers alone. Check `MEM /D /P` after boot. If SMARTDrive is
active, fewer primary buffers may save memory. If ordinary file access is
slow without SMARTDrive, compare 10–20 buffers under the same workload.
Back up the file first and change one setting at a time.

Each command has its own counts, syntax and advice. In a file containing
`BUFFERS=20,2` and `STACKS=9,128`, the stack trial still costs 1,152 extra
bytes before overhead. Repeated, conditional or malformed BUFFERS entries
do not change STACKS advice, and the reverse also holds. Sections, INCLUDE
and incomplete reads affect the entire file and suppress both recommendations.

See [MS-DOS BUFFERS syntax](https://dos-help.soulsphere.org/help.hlp/Buffers.html),
[MS-DOS tuning notes](https://dos-help.soulsphere.org/help.hlp/Buffers--Notes.html)
and [Microsoft KB 232557](https://ftp.zx.net.nz/pub/archive/ftp.microsoft.com/MISC/KB/en-us/232/557.HTM).

#### Reviewing the last drive letter in CONFIG.SYS

Run `WHPPROBE /LASTDRIVE`, `WHPPROBE --lastdrive` or press **L** on the
DOS version and memory screen. To review another file, use a command
such as `WHPPROBE /LASTDRIVE A:\CONFIG.SYS`. WHPPROBE reads the file
without changing drives, probing media or modifying the file.

`LASTDRIVE=M` requests 13 letter slots from A through M. Use a single
letter without a colon. The report accepts lowercase input. The DOS 7
profiles also recognize `LASTDRIVEHIGH`, which requests upper memory
for the drive data. The letter range stays the same.

DOS may need a higher limit to accommodate drives assigned at boot.
WHPPROBE cannot establish the actual limit or which letters are free
from CONFIG.SYS alone. Keep a working configuration. For example, if
`LASTDRIVE=D` is set and MSCDEX needs E, allow at least E. Account for
SUBST aliases and network mappings as well. If Z is already specified,
check for letter conflicts. An omitted directive leaves the default to DOS.
The same profile, boot menu and input checks apply to all three reports.

See [MS-DOS 6.22 LASTDRIVE](https://www.infania.net/misc/dos622help/lastdrive.html),
[drive assignments at startup](https://freedos.link/OS/Using_MS-DOS_622.pdf#page=826)
and [Microsoft KB 232557](https://ftp.zx.net.nz/pub/archive/ftp.microsoft.com/MISC/KB/en-us/232/557.HTM).
Run `./build test-dos-lastdrive`, `./build test-dos-buffers` or
`./build test-dos-stacks` for the combined CONFIG.SYS regression suite.

#### Reviewing HIMEM.SYS A20 machine selection

Run `WHPPROBE /HIMEM`, `WHPPROBE --himem` or press **H** on the DOS
version and memory screen. An explicit file path can be supplied, just
as with STACKS. This reports the requested `/MACHINE:` or `/M:` switch
from an exact HIMEM.SYS DEVICE directive, with numeric and named values
normalized to the historical handler code. Without a switch it reports
automatic selection. It does not prove which driver or handler loaded.
Nonstandard paths/renamed drivers, alternate configuration files and
DEVICEHIGH placement require separate review. Duplicate drivers or
switches, conditional commands, menus, includes and incomplete scans
suppress handler recommendations; non-MS-DOS profiles get no MS-DOS advice.

Microsoft [KB Q72302](https://legacyupdate.net/kb/article/72302/specifying-a20-handlers-with-himem.sys-m-in-ms-dos)
documents historical handlers 1–17 and their aliases, including AT (1),
PS/2 (2), Vectra A/A+ (4), FASTHP (14) and Dell XBIOS (17). These names
identify particular historical machine/firmware methods, not a vendor's
entire product family. Versions of HIMEM may differ; check the actual
driver documentation, especially on DOS 7.10/Windows 98. A modern HP
Pavilion is not identified as a Vectra simply by its vendor name.
Use `/A20` and `/XMS` to collect current BIOS and manager evidence,
independently of the file. Even a BIOS report of 8042 or port 92h does
not establish the correct historical handler. Do not override a working
configuration. If HIMEM cannot control A20, first confirm the exact
machine and version, back up CONFIG.SYS, and prepare recovery media.
Only then consider the documented handler for that hardware; see
[Microsoft KB Q96711](https://jeffpar.github.io/kbarchive/kb/096/Q96711/)
for the startup error, verbose output and recovery procedure.

The report uses no XMS/EMS manager, performs no A20 writes or controller
accesses, and never edits CONFIG.SYS. Run `./build test-dos-himem` for
the combined host fixtures, including all documented numerical codes and
aliases. The source-built DOS workflow links the report into WHPPROBE.

#### Reviewing Windows [VCACHE] in SYSTEM.INI

Use an explicit path: `WHPPROBE /VCACHE C:\WINDOWS\SYSTEM.INI`.
To tailor the guidance for a confirmed Windows 98 SE installation
with 4096 MiB of installed RAM, use:

```text
WHPPROBE /VCACHE C:\WINDOWS\SYSTEM.INI 98SE 4096
```

The optional release is `95`, `98`, `98SE`, `ME`, `WFW311` or
`UNKNOWN`. The optional final argument is installed RAM in MiB, supplied
by the operator. Neither the file path nor a DOS 7.10 version proves
which Windows installation is being examined. An omitted release gets
only conditional Windows 9x guidance; WFW 3.11 does not receive the
Windows 9x workaround. No BIOS scan or Windows mode switch is required.

The read-only parser recognizes case-insensitive [VCACHE] MinFileCache
and MaxFileCache decimal KiB values, records ChunkSize without assigning
a tuning value, and reads [386Enh] MaxPhysPage separately as a hexadecimal
count of 4-KiB pages. It never echoes unrelated settings; it does not
execute or modify the file. Duplicate relevant sections or keys,
malformed values, unsupported numeric forms, contradictory minimum and
maximum, and ambiguous explicit zeros suppress recommendations.
Inline comment-like suffixes on numeric values require manual review.
CR, LF, CRLF and DOS Ctrl-Z are supported. NUL bytes, read errors, lines
over 255 bytes and input over 65,535 bytes stop the scan without advice.

[Microsoft KB 253912](https://ftp.zx.net.nz/pub/Patches/ftp.microsoft.com/MISC/KB/en-us/253/912.HTM)
documents Win95/98/98 SE/Me system-arena exhaustion when more than 512 MiB
is installed. For *that symptom*, `MaxFileCache=524288` or less is the
documented ceiling, **not** an optimal cache size or a universal boot
fix. Preserve a lower working limit; do not set the maximum below the
minimum. AGP apertures also consume addresses. [KB 304943](https://ftp.zx.net.nz/pub/Patches/ftp.microsoft.com/MISC/KB/en-us/304/943.HTM)
describes separate Win98/Me instability above 1 GiB with boot looping
above 1.5 GiB; `[386Enh] MaxPhysPage=40000` (hex) limits the physical
memory Windows can address to 1 GiB. Decreasing VCache alone is not a
fix for that issue. Neither setting measures actual usable Windows RAM;
the tool recommends reviewing the separate limit rather than forcing it.
See also [KB 108079](https://jeffpar.github.io/kbarchive/kb/108/Q108079/)
for the original KiB semantics. Back up SYSTEM.INI before manual
changes and test one setting at a time.

Run `./build test-dos-vcache` for 37 parser/argument fixtures.
The source-built DOS CI links the parser into WHPPROBE; no actual
Windows boot or system-arena allocation is tested here.

#### Read-only memory-resource survey

Choose **DOS version and memory** from the WHPPROBE menu, then press
**M** to run the on-demand memory resource survey. It compares
firmware-reported memory boundaries with PCI BAR start addresses, without
scanning the bus simply because the DOS-version page was opened.
The report gathers INT 12h, BDA 0040:0013h, the tentative EBDA segment
at 0040:000Eh (which may also be LPT4), and INT 15h AH=88h as a
**legacy, incomplete** extended-memory estimate. A missing value is
reported as unknown; inconsistent conventional/EBDA boundaries are
flagged rather than silently merged.

```text
WHPPROBE.EXE /M > MEMORY.TXT
```

Before the A20 and PCI queries, the report asks INT 15h E820h for
full-width firmware address ranges on a 386 or newer processor.
Both the physical base and byte length are 64-bit values. It counts
nonoverlapping enabled Type 1 ranges, including portions above 4 GiB,
and reports the highest exclusive end separately. Neither value is
physical DIMM capacity, DOS free memory or the XMS manager's allocation
limit. Reserved ranges and disabled descriptors do not count as RAM.
Unsupported requests, invalid signatures/sizes, arithmetic overflow,
repeated continuation tokens, conflicting ranges, and maps exceeding
128 replies produce no total; INT 15h/88h remains a legacy estimate,
not a fallback total. The CPU test restores FLAGS and older processors
never execute 386 instructions. All firmware writes are to the
caller's normal low-memory descriptor buffer, never to described RAM.
See [ACPI §15.1](https://uefi.org/specs/ACPI/6.5/15_System_Address_Map_Interfaces.html)
and run `./build test-dos-memory-survey` for the host boundary fixtures.

The survey includes two A20 queries before any PCI enumeration, even
when the conventional memory limit is untrusted. To ask only about A20,
use `WHPPROBE /A20` or `WHPPROBE --a20`. For example, capture a snapshot
before loading a memory manager and compare it with one taken afterwards.

- [INT 15h AX=2402h](https://fd.lod.bz/rbil/interrup/bios_vendor/152402.html)
  reports whether address line 20 is enabled. Only a successful AL of 0
  or 1 is accepted. CX=FFFFh can indicate an AMI controller timeout.
- [INT 15h AX=2403h](https://fd.lod.bz/rbil/interrup/bios_vendor/152403.html)
  lists the 8042 keyboard controller and port 92h in BX bits 0 and 1.
  Bit 15 flags extra data. Reserved bits make the mask suspect. An empty
  list gives no evidence about the current state or the method in use.

Each answer requires carry clear and AH zero. Either call can fail
independently. An unavailable answer is printed as unknown and does
not change the report exit status. Firmware or a DOS memory manager
can supply these answers. WHPPROBE issues no enable or disable requests,
performs no RAM alias test and does no direct controller I/O. The report
does not establish HMA availability, XMS ownership or usable RAM size.
Run `./build test-dos-a20` for simulated interrupt and output tests.

#### Extended memory manager (XMS)

Use `WHPPROBE /XMS` or `WHPPROBE --xms` for the manager alone. The
memory survey also queries XMS before looking for a PCI BIOS. The report
uses the [XMS specification](https://www.edm2.com/index.php/EXtended_Memory_Specification_v3.0)
and the [driver interface](https://fd.lod.bz/rbil/interrup/memory/2f4310.html).

- INT 2Fh/4300h must return AL=80h before 4310h supplies the ES:BX
  entry point. The probe rejects addresses in the IVT, BIOS data area
  or video aperture and those at or above 1 MiB. It assumes a working
  installed manager. No particular DOS vendor or CONFIG.SYS name is required.
- Function 00h identifies the XMS specification version and raw driver
  revision. HMA presence tells you whether it exists, not who owns it.
  Function 07h samples A20 separately from the BIOS. A manager can
  change the state between samples.
- Compare total free KiB with the largest single free block. The total
  can span several blocks. Neither number measures installed RAM. On a
  386 or later with XMS 3.0+, function 88h supplies 32-bit sizes and
  the highest address known to the manager. Gaps can exist below it.
  Older systems and managers without 88h use the labeled 16-bit 08h
  result, limited to 65,535 KiB per field. The HMA is excluded.
- An absent manager, unsupported query or inconsistent count does not
  stop the rest of the survey. No blocks or handles are requested,
  no A20 changes are requested and no HMA or UMB reservation is attempted.

Run `./build test-dos-xms` for synthetic reports. The DOS workflow uses
the link map to exercise the actual small-model XMS transport inside
WHPPROBE.EXE against a simulated interrupt and far-call handler.

#### Expanded memory (EMS)

Run `WHPPROBE /EMS` or `WHPPROBE --ems` from a plain DOS boot. No XMS,
HIMEM.SYS, EMM386, PCI BIOS or extra program is required. The same
check runs in `/M` independently of the BIOS estimates and XMS result.

WHPPROBE asks DOS for the INT 67h vector (INT 21h AX=3567h) and reports
its segment and offset. It checks for the eight-byte EMMXXXX0 name at
offset 000Ah in the vector segment, following the
[LIM EMS 4.0 vector technique](https://github.com/OpenRakis/Spice86/wiki/LIM-4.0-Specs-%28EMS%29).
An empty vector, unsafe address or missing signature ends the EMS check
without issuing INT 67h. The standalone command returns success and the
memory survey continues. Capacity remains unknown. An unrecognized hook
can hide a manager, and this check cannot rule out a physical EMS board.

A recognized handler must pass status (40h) and version (46h) before
the [page-count query](https://fd.lod.bz/rbil/interrup/memory/6742.html).
This order avoids the documented DOS 6.0 EMM386 AUTO problem. A manager
can activate itself in response to a query. Free and total counts are
in 16 KiB pages. The page-frame segment (41h) is reported separately.
WHPPROBE never maps, allocates or frees pages, reads frame contents
or programs EMS hardware. Do not add EMS and XMS totals together because
the two services can share memory.

`./build test-dos-ems` checks synthetic reports. DOS CI runs the linked
16-bit detector with simulated vectors and checks every interrupt.

#### Memory manager identity (QEMM and 386MAX)

The `/EMS` and `/M` reports separately check two named DOS devices
(`QEMM386$` and `386MAX$$`) by opening them read-only, querying character
device status (INT 21h AX=4400h) and closing every opened handle. A regular
file with the same name is not device evidence. An inaccessible name is
unknown, not proof the provider is absent; both names are ambiguous.

Only after the EMS vector, signature, status and version checks succeed,
WHPPROBE issues INT 67h AH=3Fh with CX=5145h, DX=4D4Dh. AH=0 and a plausible
ES:DI are evidence of a shared QEMM/old VCPI compatibility entry point,
**not** full QPI support or QEMM identity. The pointer is reported but
never dereferenced or executed. Qualitas's 386MAX also answers this check
([historical RBIL](https://delorie.com/djgpp/doc/rbinter/id/35/74.html),
[original MAX source](https://github.com/sudleyplace/386MAX/blob/f743b78dc6732075e93909aeea368187125aefbe/386MAX/QMAX_I67.ASM#L620-L663)).
No vendor-specific IOCTL data calls, EMS allocations, DMA transfers or
configuration edits are made. Device open/close callbacks may run, and a
manager may activate on an EMS query. Names are supporting evidence only.

`./build test-dos-ems` covers false file hits, device and compatibility
replies, ambiguous identities, errors and unsafe pointers; DOS CI checks
the linked transport with simulated interrupt handlers.

#### DOS Protected Mode Interface (DPMI)

`WHPPROBE /DPMI` (or `--dpmi`) issues the real-mode/V86 installation
query INT 2Fh AX=1687h. The same check is included in the opt-in /M
memory survey, independent of the XMS and EMS replies. A nonzero AX is
reported as not detected, not proof that a program cannot load its own
DPMI host. No private area is allocated and the returned ES:DI mode
switch address is displayed but never executed. Do not use INT 31h in
a real-mode DOS utility just because an INT 31h vector looks present.

The report distinguishes 16-bit-only hosts from hosts advertising
32-bit clients (BX bit 0), gives the processor code (CL), decimal
version (DH:DL, e.g. 005Ah is 0.90), and the private-data paragraph
count converted to bytes. Inconsistent responses such as a null/IVT
entry, missing outputs, incompatible 286/32-bit flags or an invalid
minor-version byte suppress capability claims. Reserved flag bits
remain uninterpreted; the entry address is not dereferenced or treated
as a proof of host authenticity. This does not infer available
protected-mode memory, paging, selector counts, DOS extender support
or Windows version from a host's advertisement. DPMI memory/service
tests require a separate actual protected-mode client.

See the [DPMI installation-query specification](https://www.delorie.com/djgpp/doc/dpmi/api/2f1687.html)
and [client initialization](https://www.delorie.com/djgpp/doc/dpmi/ch4.1.html).
Run `./build test-dos-dpmi` for simulated host replies. The DOS CI also
exercises the linked real-mode query without entering protected mode.

#### PCI memory comparison

The memory scan uses the preexisting read-only PCI BIOS transport and
BAR decoder. Only **enabled PCI MMIO BAR base addresses** are checked
against the credible conventional limit; raw BAR size and the actual
memory allocation are unknown. A suspicious base inside conventional
RAM is a **potential conflict**, not proof of a faulty driver. EBDA,
low-memory gaps, the VGA aperture and ROM/UMB areas are distinguished
without automatically treating intentional hardware mappings as errors.

This does **not** sweep or modify RAM, test for failing DIMMs, locate
all DOS allocations, enumerate EMS or XMS handles or inspect drivers' DMA buffers. Windows 95 driver ownership
and physical memory stability remain unverified. The /R and /A reports
are unchanged; the memory survey is an additional opt-in report.

#### ATA/ATAPI revision evidence (explicit IDENTIFY)

`WHPPROBE /ATA P0`, `P1`, `S0`, or `S1` requests information for one
primary/secondary device 0/1. This is **not** part of the automatic report
or menu. Run it only from standalone real-mode DOS, without a disk driver
or resident utility concurrently using the channel. It refuses protected
mode/V86, a missing or incomplete PCI BIOS inventory, conflicting legacy
IDE decoders, native PCI/RAID/AHCI modes, and unverified controllers.
Currently live access is restricted to the Intel PIIX3 (8086:7010) whose
selected compatibility channel has verified IDETIM/I/O enable and bus
mastering disabled. It is not yet a physical AMD FCH/AHCI test.

The probe checks alternate status, refuses a busy or pending data phase,
selects only the requested device and issues IDENTIFY DEVICE (ECh) or
IDENTIFY PACKET DEVICE (A1h). Packet selection requires the ATAPI
14h/EBh signature, including an explicit abort of the ATA request if
needed. It uses bounded polling and reads the single 256-word information
block. It issues no media data transfer, SET FEATURES, write command,
reset, DMA, device-control or PCI configuration write. It may acknowledge
the probe's interrupt after completion; exclusive access matters. On a
busy/incomplete command it leaves the device alone rather than force a
reset. A refusal or timeout is unknown, not proof that the drive is absent.

For an ATA device behind another controller (including SATA or FCH),
`WHPPROBE /ATAFILE IDENTIFY.BIN` decodes one previously captured,
little-endian 512-byte IDENTIFY block without any controller access.
The decoder rejects empty/floating-bus blocks, invalid optional checksums,
and contradictions between the command type and word 0. It distinguishes
ATA, CompactFlash and ATAPI peripheral types, including optical drives.
Word 80 is a bitmap: report every advertised historical ATA-1 through
ATA/ATAPI-7, ATA8-ACS and ACS-2 through ACS-5. Zero/all-ones means
unreported; unknown/reserved bits are not guessed. Word 81's minor
revision code is retained rather than conflated with the major version.
These are device-reported claims, not negotiated SATA link rate,
controller capability or proof of driver compatibility.

References: T13 [ATA/ATAPI-5 working draft](https://www.rockbox.org/realwiki/pub/Main/DataSheets/ata-atapi-v5.pdf),
[ATA8-ACS working draft](https://tc.gtisc.gatech.edu/cs3210/2017/spring/r/hardware/ATA8-ACS.pdf),
and [T13 standards list](https://t13.org/standards-published). Run
`./build test-dos-ata` for synthetic command, status, revision and
binary-file validation. Real hardware I/O has not been tested.

#### Explicit legacy ACPI firmware scan

Run `WHPPROBE.EXE /C` (or `--acpi`), or choose **DOS version and
memory** and press C. The scan is independent of the PCI BIOS and does
not run during the existing default or redirected PCI report.

Following [ACPI 6.5 §5.2.5.1 and §5.2.5.3](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html#root-system-description-pointer-rsdp),
the utility examines 16-byte boundaries in the first KiB of a credible
EBDA (BDA 0040:000E, bounded by INT 12h and the VGA aperture), then
the E0000h–FFFFFh firmware window if needed. It requires the complete
eight-byte signature and ACPI 1.0 checksum. Revision 2 and later also
require a valid extended length and complete extended checksum. The
scan admits at most 4096 bytes per candidate and refuses to read beyond
the selected window. A corrupt candidate cannot prevent later matches.

The report gives the RSDP address, revision and advertised RSDT/XSDT
addresses, including both halves of the latter. It does **not** follow
these pointers, map extended memory, evaluate AML, read ACPI hardware
registers or change power state. A valid RSDP is firmware publication
evidence, not proof that DOS or Windows is using ACPI. A negative
scan does not rule out UEFI-only publication or a virtual DOS memory
view. Exit 0 means a valid RSDP was found; 1 means none was validated.
Use a real-mode DOS environment; virtual DOS mappings may differ.

`./build test-dos-acpi-scan` exercises synthetic memory only; DOS CI
compiles/links the scanner into the actual WHPPROBE MZ executable.

#### Interactive DOS diagnostics menu

`WHPPROBE.EXE` now opens an MSD-style **read-only** text menu when standard
input and output have DOS console capabilities. Use Up and Down to
select a section, then press Enter. The digits 1–9 open sections
directly. Esc or Q returns to the main menu from a section and exits
from the main menu. Zero also exits from the main menu.

From **1** use M for memory and PCI, C for ACPI, or T, B, L and H for
STACKS, BUFFERS, LASTDRIVE and HIMEM. From **2** use S for explicit COM status.
In a PCI device summary, R reads the configuration registers and
Enter or N advances to the next device. At a **More** prompt, use Enter
or Space to continue and Esc or Q to return to the main menu.

WHPPROBE clears and positions the cursor on the active BIOS text page.
It uses compact headings in 40 columns and checks the cursor before
long blocks of output. Extended row counts require a plausible BIOS
data area row count and enough video page storage. The fallback is 25
rows. Unknown modes use plain separators without clearing or paging.
No video mode change or ANSI.SYS driver is required.

If either handle is a file, NUL or another non-console device, or DOS
cannot identify it, the no-argument command streams the report without
keyboard prompts. Existing `WHPPROBE.EXE > PCI.TXT` scripts still work.
Force a conventional report with `/R` or all PCI registers with `/A`:

```text
WHPPROBE.EXE
WHPPROBE.EXE /R > PCI.TXT
WHPPROBE.EXE /A > ALLPCI.TXT
WHPPROBE.EXE /?
```

Interactive PCI detail pages read full 256-byte PCI BIOS configuration
snapshots **only when R is selected** and fall back to the saved
64-byte header on a failed read. No BAR sizing writes, MMIO access,
driver installation, or hardware initialization is performed.
Host-side synthetic menu tests do not substitute for an OpenWatcom
16-bit build and emulator or hardware execution.
With a DOS-compatible, BIOS-based Pavilion boot environment,
**copy** `WHPPROBE.EXE` to removable media, then run from genuine DOS
or Windows 95 restarted into MS-DOS Mode:

```text
WHPPROBE.EXE > PCI.TXT
```

Examine each type-1 bridge's observed primary/secondary/subordinate
bus range and compare it with the bus where the Realtek endpoint is
actually enumerated. Do not assume bus 3 (or any other fixed bus
number) from a past observation. Compare the read-only snapshot with
historical LISTPCI and Windows 95 Device Manager evidence.
`TxConfig` offset `0x40` belongs to the Realtek NIC's **device
register map**, *not* to PCI configuration offset `0x40` and is never
read by this program. A `10EC:8168` identity or PCI revision byte
therefore does not by itself establish an RTL8111E silicon revision.

The read transport (`pci_bios_read.[ch]`) accepts a mockable word
reader. Its synthetic host regressions cover success, missing
devices, unsupported sizes, little-endian decoding, partial failures
and output preservation; the independent MZ checker rejects
structurally invalid DOS executables. An actual DOS target build
requires pinned native OpenWatcom binaries **and** DOS runtime
libraries; a source checkout does not suffice. No successful
Pavilion DOS run or authentic Win95 PCI bridge driver is claimed.

The default ABI/RTL/ALL workflows retain their previous software
targets; the DOS executable build is **opt-in** so an ordinary `all`
build does not silently incur the OpenWatcom DOS toolchain cost.

Historical contracts:
- PCI BIOS v2.x INT 1Ah: https://fd.lod.bz/rbil/interrup/bios_expansion/1ab101.html
- Read Configuration Word B109h: https://www.delorie.com/djgpp/doc/rbinter/id/86/23.html
- OpenWatcom 16-bit DOS tools: https://open-watcom.github.io/open-watcom-v2-wikidocs/cguide.html
- Windows 95 Restart in MS-DOS Mode: https://www.betaarchive.com/wiki/index.php/Microsoft_KB_Archive/138996
- NDIS 2 real-mode compatibility via NDIS2SUP.VXD: https://techshelps.github.io/MSDN/DNWIN95/HTML/S637B.HTM

### PIIX3 IDE PCI snapshot and QEMU compatibility test

The Intel 82371SB IDE function (8086:7010) has a separate decoder in
`drivers/storage/piix3_ide/pci_snapshot.{h,c}`. It reports the PCI command
I/O and bus-master bits, the class/programming-interface consistency,
BMIBA's 16-byte I/O aperture format and whether its base is assigned,
and both IDETIM values when a complete snapshot is available. These are
register-derived expectations, not observations of actual I/O decoding,
interrupt delivery or attached ATA/ATAPI drives. A missing 64-byte-header
extension is not equivalent to an IDETIM value of zero. The two nominal
compatibility command/control port pairs and IRQ numbers are reported
without accessing the ports. PIIX4 (8086:7111) and AHCI are not aliases.

Primary reference: Intel [82371FB/82371SB PCI ISA IDE Xcelerator,
290550-001, May 1996](https://bitsavers.trailing-edge.com/components/intel/pci/290550-001_82371FB_82371SB_PCI_ISA_IDE_Xcelerator_199605.pdf),
function 1 configuration registers, §2.3. In the WHP QEMU fork the
corresponding model is `hw/ide/piix.c` and the opt-in strict decode logic
is in `hw/ide/pci.c`. The probe does not assume the optional emulation
strictness is active; it reports the silicon-derived expected decode.

```sh
./build test-pci-piix3-ide
python3 tools/qemu_piix3_snapshot.py --qemu /path/to/qemu-system-i386
```

The second command starts a paused, diskless disposable emulator, uses
qtest to read the PIIX3 PCI configuration from the `pc` machine, and
runs the same C decoder as the DOS utility. It also checks that the
`q35` machine does not expose that PIIX3 IDE identity. Its only port writes
are to the virtual PCI configuration-address selector (CF8), never to
configuration data (CFC), ATA ports or DMA. Linux CI uses the distribution
QEMU as a baseline. Supplying a locally built WHP QEMU verifies that
particular fork build. Neither test proves DOS boot, ATAPI packet I/O,
actual IRQ delivery or an installable Windows driver.

## Video ports report (2026-12-31)

Run `WHPPROBE.EXE /D` (or `--ports`), for example `WHPPROBE /D > PORTS.TXT`.
It lists the DVI, VGA and other ports that AMD's video BIOS describes. It reads
memory at `C0000h` only. See [Video ports](video-ports.md).

## VESA video report (2026-12-31)

Run `WHPPROBE.EXE /V` (or `--vesa`), for example `WHPPROBE /V > VESA.TXT`.
It lists the video BIOS's VESA version, video memory, every linear framebuffer
mode, and whether monitor data, power saving and the 32-bit table are offered.

- **Reads only:** it calls `INT 10h` functions `4F00h`, `4F01h`, `4F0Ah`,
  `4F10h` (subfunction 0) and `4F15h` (subfunctions 0 and 1). It sets no mode.
  Reading monitor data can make some screens flicker briefly.
- **Notes on a mode:** `COLOR-LAYOUT`, `LINE-DIFFERS`, `NO-ADDRESS`, `TOO-BIG`.
- **Tested:** `./build test-dos-vesa-report` uses synthetic BIOS answers. The
  built program was also run under FreeDOS in QEMU 8.2.2 with five video
  configurations. Real hardware is not tested yet.

See [the display driver notes](win98se-display.md) for what the results mean.

### HD Audio controller audit

Run `WHPPROBE /HDA` for the PCI BIOS-visible HDA functions only, or use
menu item 6. The standard /R and /A reports use the same decoder.
Intel 8086:2668 (ICH6), 8086:27D8 (ICH7) and 8086:293E (ICH9) are
specific PCI identity hints; other Intel IDs remain generic.
AMD 1022:780D Azalia and GPU/HDMI HDA functions are separate endpoints.
AC'97 (04:01) and nonstandard class/interface or header types are not
accepted as HDA. The report retains the subsystem and revision,
PCI memory-decode and bus-master bits, assigned BAR0 including its high
32 bits, and legacy IRQ hints. BAR size and physical mapping are unknown.

`WHPPROBE /HDAFILE HDA.BIN` reads exactly 96 bytes of a previously
captured HDA controller MMIO register area, starting at offset zero, not
PCI config space. It reports controller version, stream counts, serial
outputs, 64-bit DMA capability, reset state, latched STATESTS and supported
ring sizes. STATESTS can be acknowledged/cleared by software, so zero
does not establish the absence of a codec. A set bit is not a codec ID.
The utility never maps an arbitrary physical BAR, changes reset, clears
status, sends codec verbs or starts DMA. A separate trusted capture is
required. No HDA driver or physical sound functionality is proven.

References: [Intel HDA 1.0a specification](https://www.intel.com/content/dam/www/public/us/en/documents/product-specifications/high-definition-audio-specification.pdf)
(sections 3.1.3, 3.3 and 4.3), [ICH7 specification update](https://www.intel.com/Assets/PDF/specupdate/307014.pdf)
and [QEMU's ICH6/ICH9 controller identities](https://github.com/qemu/qemu/blob/master/hw/audio/intel-hda.c).
