# WHP-Drivers — RTL8111E Ethernet adapter, INF and miniport development

This document preserves detailed research moved from the root README. Commands and relative source paths in code blocks are relative to the **repository root**. See [the project overview](../README.md) for the shortest supported entry points.

## Realtek RTL8111E (HP Pavilion p6-2310; staged miniport development)

### RTL8111E Windows 95 RTM network INF research gate (2026-10-23)

`packaging/win95rtm/RTL8111E.INF` now exists as an **intentionally
non-installable** Net-class research scaffold. Its active metadata is
limited to `[Version]` (`Signature="$CHICAGO$"`, `Class=Net`,
provider), `[Manufacturer]`, an **empty** `[WHP.RTL8111E]` model
section, and `[Strings]`. The PCI candidate
`PCI\\VEN_10EC&DEV_8168` appears **only in comments**: this is a
family-wide RTL8168/RTL8111 ID, not a proven RTL8111E revision nor a
verified Windows 95 RTM PCI enumeration. The file has **no active
hardware binding, AddReg, CopyFiles, install section or executable
reference**. Do not copy it into `WINDOWS\\INF` or use Add Hardware
with it.

Period Windows 95 network INF evidence identifies the future activation
pieces: PCI device/model match, `.ndi` install section,
`DevLoader=*ndis`, `DeviceVxDs` referencing a real miniport `.SYS`
(not a renamed full-MAC `.VXD`), `Ndi\\Interfaces` with
`UpperRange=ndis3` / `LowerRange=ethernet`, `Ndi\\Install`
registration, source/destination file tables, and actual copied-driver
provenance. Those details are **checklist comments only**, not copied
guesses from a modern Windows NT `AddService` INF. A 1990s 3Com
`w95el90x.inf` is an informative historical witness, but its own
dual NDIS 2/3/4 settings and chip IDs are **not** this driver's ABI.

Run the narrow or combined checks (Python 3 only):

```sh
./build rtl8111e-inf-check
./build inf-check                 # Radeon + RTL8111E research scaffolds
WHP_DRIVER_PROFILE=rtl8111e ./build.sh test-fast
```

`tools/verify_rtl8111e_inf.py` rejects any new active key/section,
model mapping, copied binary, NT service stanza, malformed encoding,
removed safety notice, or changed documented PCI candidate.
`tests/test_rtl8111e_inf.py` adds 13 fail-closed regression cases;
the RTL8111E smoke target now runs the INF gate before compiling.
The existing Radeon INF tests remain unchanged. No driver binary is
built or installed as a consequence of this file or these commands.

To activate a real NIC package later, first obtain the exact target
PCI revision/subsystem, confirm Windows 95 RTM sees the PCI bridge,
finish the NDIS 3.1 adapter and DMA/cache/interrupt behavior, compile
and link against authenticated NT 3.51 DDK headers and import libs,
verify the actual driver image/loader in a disposable RTM guest, then
derive an installable INF from inspected period NET*.INF examples.

Evidence:
- Windows 95 DDK network differences and CardType / INF instructions:
  https://techshelps.github.io/MSDN/WIN95DDK/HTML/S2D16.HTM
- Historical 3Com Windows 95 network INF (comparison, not template authority):
  https://files.mpoli.fi/unpacked/hardware/net/3com/3c90xx2.exe/w95el90x.inf
- Microsoft NDI binding direction (modern description; cross-check only):
  https://learn.microsoft.com/en-us/windows-hardware/drivers/network/specifying-binding-interfaces



The HP Pavilion p6-2310 (H3Y76AA) has a reported Realtek RTL8111E
PCI Express Gigabit Ethernet controller. Prior WHP LISTPCI observations
found the controller at PCI bus 003, device 00, while Windows 95 RTM
Device Manager did not expose it. Windows 95 RTM `PCI.VXD` version
4.00.950, the exact PCI device/function/revision/subsystem IDs and the
PCIe bridge enumeration path remain separate verification gates.

The RTL8168/RTL8111 family shares PCI vendor/device ID `10EC:8168`;
that ID is **not** enough to distinguish RTL8111E from other revisions.
`drivers/network/rtl8111e/` now contains a portable data-only core
which checks Ethernet-class PCI identity (`02:00`), classifies externally
supplied `TxConfig` (register offset `0x40`) signature snapshots into
E1/E2/EVL candidates, and validates externally supplied MAC-address bytes.
Revision masks follow the Linux `r8169` chip table; unsupported signatures
remain *family candidates*, not asserted RTL8111E matches. No source code
in this module enumerates PCI, maps BARs, reads MMIO, or touches hardware.

Run `./build smoke-rtl8111e` for pinned LLVM i386 COFF compilation
and native-host regression tests (provided pinned toolchain is built).
An independent host Clang check also compiled the same source into
i386 COFF and passed the test vectors. This is **not yet an installable
Windows 95 driver**: there is no NDIS 3.1 miniport registration, LE
binary, hardware-connected DMA, IRQ handling, PHY management, transmit/receive path,
or active binding INF. A deliberately non-installable INF research scaffold
now exists; see its separately enforced safety gate above. Nothing has
been loaded on the Pavilion.

Keep the existing `./build ndis31-ddk-check` historical NT 3.51 DDK
gate. A loadable driver also requires read-only PCI inventory and a
verified Windows 95 RTM bus-enumeration path. Do not substitute NDIS 2
DOS, NDIS 5, an NT `.SYS`, or later Win9x headers without an explicit
compatibility analysis.

### RTL8111E read-only PCI configuration snapshot gate (2026-11-18)

The RTL8111E identity core now provides
`whp_rtl8111e_decode_pci_snapshot()`, a hardware-free decoder for a
caller-supplied **raw little-endian** PCI configuration-space byte dump.
It needs at least the 64-byte type-0 endpoint header; up to the first
256 bytes are relevant when interpreting standard PCI capabilities.
It records vendor/device ID, PCI revision (not chip XID), class and
programming interface, multifunction bit, PCI command/status, raw six
BAR slots, subsystem IDs, and legacy interrupt pin/line. BAR slots are
**not** decoded as validated physical mappings or written/probed for size.
PCI command bus-master/memory-decode flags are observed, not enabled.
A type-1 PCI bridge is rejected as a NIC endpoint, not misread as a
type-0 subsystem/BAR layout.

A bounded, cycle-checking parser follows the standard capability-list
pointers and reports PCIe, PM, MSI and MSI-X offsets only after the
entire chain is available and structurally valid. A 64-byte-only
snapshot with an advertised capability list is reported as **truncated**,
not falsely interpreted as lacking PCIe. Missing devices, malformed
pointers, cycles and unsupported header types have explicit outcomes.
These offsets indicate advertised capability structures, **not**
working legacy Win95 interrupt routing, MSI support or an authenticated
RTL8111E revision. Existing `TxConfig` E1/E2/EVL classification remains
separate because PCI revision IDs are not Realtek MAC XID signatures.

```sh
./build test-rtl8111e-pci-snapshot
WHP_DRIVER_PROFILE=rtl8111e ./build.sh test-fast
```

The new host-only test target compiles the pure decoder with a native
C compiler and exercises fabricated valid, truncated and malformed
configuration snapshots. It never bootstraps LLVM or accesses PCI.
`smoke-rtl8111e` additionally includes it after i386 COFF identity
compilation. Supply an actual configuration snapshot from an
independently trusted read-only inventory source **before** deriving
machine-specific claims. This does not add a PCI enumeration interface,
loadable NDIS miniport, firmware access, interrupt registration or DMA.

PCI header offset and capability definitions:
https://github.com/torvalds/linux/blob/master/include/uapi/linux/pci_regs.h

### RTL8111E DMA descriptor and ring core (2026-10-23)

The project now has an actual descriptor/ring **software implementation** in
`drivers/network/rtl8111e/dma_ring.h` and `dma_ring.c`, plus host-side
simulation vectors `tests/rtl8111e-dma-ring.c`. Unlike the earlier
identification and lifecycle-only code, this module writes and consumes
RTL8168-family **16-byte** TX/RX descriptors in little-endian byte layout:
`opts1`, `opts2`, address low and address high. It controls OWN
(bit 31), ring-end/EOR (bit 30), first-fragment/FS (bit 29), and
last-fragment/LS (bit 28). It checks the RX error summary, rejects
fragmented frames, and subtracts the four FCS bytes from valid RX
lengths. Offloads, jumbo frames and chained fragments are intentionally
not enabled.

**Boundaries and safeguards:**
- Only caller-supplied **already-mapped bus addresses**, never CPU virtual
  pointers converted into physical addresses. The first implementation
  conservatively requires a 32-bit address range, aligned 256-byte ring
  base, and eight 16-byte descriptors per ring. These are project policy
  limits, **not** claims about the RTL8111E's maximum DMA capabilities.
- Bounded 60–2048-byte TX frames and 64–2048-byte RX buffers; rejects
  address overflow, zero/oversized lengths, queues at capacity, and
  rebinding live rings. Buffer addresses cannot cross the 4 GiB ceiling.
- A six-function DMA **platform hook contract** supplies data synchronization,
  descriptor preparation **before OWN**, publication **after OWN**,
  completion acquisition, read barriers after cleared OWN, and RX data
  synchronization. It MUST be implemented by authenticated historical
  NDIS/OS services. A compiler fence or no-op hook is insufficient.
- Hardware completion does **not** automatically retire NDIS ownership.
  `whp_dma_complete` returns the descriptor result and leaves the
  buffer **CPU-held**; only `whp_dma_ack` after NDIS TX completion or
  RX payload copying/drop can retire its lifecycle ticket. Reset/halt
  remains blocked until both DMA rings and the lifecycle core are drained.
- Rejects suspicious device-modified buffer addresses or EOR bits and
  never releases DMA memory while ownership is unsettled. Synchronization
  calls must be serialized by the platform adapter; the ring is not
  inherently thread-safe.
- `whp_dma_unbind` only permits a quiesced HALTING/HALTED/RESETTING
  state and zero outstanding tickets. The verified platform must first
  disable DMA and interrupts, unmap buffers and release actual physical
  allocations; this core **does not** perform those privileged actions.

Run `./build smoke-rtl8111e` to compile `dma_ring.c` as an i386
Windows COFF object and exercise its simulator against the real portable
miniport lifecycle core. The source was also independently compiled
to i386 COFF and the DMA vectors passed locally under AddressSanitizer
and UBSan using a lightweight lifecycle mock. Those local tests are NOT
authentic NDIS driver tests.

The RTL8111E NDIS 3.1 adapter still returns failure on hardware
initialization, because the **NT 3.51 DDK DMA allocation and cache
synchronization APIs, actual PCI BAR/bus-master ownership, DMA masks,
interrupt masking and physical driver image have not been verified**.
Do not set the NIC's TX/RX ring registers or bus-master command bit
based solely on these simulated descriptors.

Hardware layout/reference witness (Linux r8169):
https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/906dde0f355bd97c080c215811ae7db1137c4af8/drivers/net/ethernet/realtek/r8169.c

NDIS shared memory context (modern documentation, NOT NT 3.51 ABI
verification):
https://learn.microsoft.com/en-us/windows-hardware/drivers/network/using-shared-memory-in-network-drivers

### RTL8111E miniport lifecycle core (2026-10-23)

`miniport_core.h` and `miniport_core.c` provide **hardware-independent**
miniport lifecycle policy, not a loadable NDIS driver or a replacement DDK.
The core implements HALTED → INITIALIZING → RUNNING and explicit
RESETTING/HALTING drain paths. Initialization rejects unknown family
signatures and unusable MAC addresses. TX and RX have independently bounded
8-ticket bookkeeping pools with monotonically increasing serials; stale,
duplicate, out-of-range and wrong-direction completions are rejected.
Exhausting the serial space fails closed rather than reusing a ticket.

After reset/halt starts, new TX/RX work is refused. The drain operation
must complete/fail its **actual NDIS requests and receive indications**
before calling the corresponding ticket-retirement functions, and both
pools must be empty before reset/halt finishes. Failure to drain returns
`WHP_MP_BUSY` without discarding ownership. A failed reset returns to
HALTED; it does not silently resume network traffic.

**Concurrency boundary:** this core has no lock and is not thread-safe.
The eventual NT 3.51/Win95 NDIS miniport adapter MUST serialize all
calls with verified historical synchronization, and MUST own hardware
memory barriers, interrupt masking, DMA synchronization, NDIS completion
semantics and timeouts. The internal ticket cap is a software testing
limit, **not** a claimed RTL8111E DMA ring size. Do not invoke the core
from concurrently executing interrupt/send/reset code without that lock.
The PCIe/PnP enumeration and historical NDIS headers remain unverified.

Run `./build smoke-rtl8111e` to compile the identification *and* miniport
policy sources as i386 COFF, run host-only identity tests, and run the
miniport lifecycle regression. `./build.sh menuconfig` also offers
`rtl8111e`, and the `all` profile now includes its smoke check.
No DMA, IRQ, PHY, real packet path, `.VXD`, INF binding or RTL8111E
hardware access has been enabled.

Evidence:
- Microsoft Windows 95 DDK network model:
  https://techshelps.github.io/MSDN/WIN95DDK/HTML/S2D14.HTM
- Linux `r8169_main.c` RTL8168E/8111E revision mask and TxConfig:
  https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/6c790212c588fddeb0d852f2790840753bb604b1/drivers/net/ethernet/realtek/r8169_main.c


### Windows 98 Second Edition NDIS 5.0 / WDM 1.00 platform gate

Windows 98 SE is a separate target from Windows 95 RTM (NDIS 3.1),
Windows 98 first edition (NDIS 4.1), Windows Me (WDM 1.05), and
Windows 2000 (WDM 1.10). For 98 SE Microsoft's version tables specify
NDIS 5.0 and WDM 1.00. In particular, WDM version cannot distinguish
Windows 98 from its Second Edition; product identity and NDIS version
must also be checked. A PCI Ethernet adapter uses the NDIS miniport
boundary; it must not be rewritten as a generic WDM IRP dispatcher or
assume Windows XP's NDIS 5.1 callbacks.

The new `drivers/network/rtl8111e/win98se_pnp.{h,c}` policy wraps the
existing shared miniport core without duplicating chip identification,
MAC validation or packet ticket accounting.

- Requires the actual target profile, NDIS and WDM versions, plus a
  normalized OS-assigned memory resource and level-sensitive IRQ. It
  rejects a missing/overflowing 32-bit memory aperture and missing or
  incompatible interrupt assignment. These constraints are conservative
  project limits, not proof of actual BAR size or maximum NIC addressability.
  A raw PCI BAR register or IRQ line is not an OS-assigned resource.
- Uses a halt/reinitialize suspend path, not an unverified claim of
  wake-on-LAN or NO_HALT_ON_SUSPEND. New traffic stops before draining;
  completion requires the adapter to establish IRQ synchronization,
  DMA quiescence, unbound rings, released resources and zero outstanding
  upper-layer tickets. Power completion must be at PASSIVE_LEVEL on
  Windows 98/Me, unlike the later NT behavior.
- Resume revalidates possibly relocated resources and preserves ticket
  serials; stale requests cannot retire new packets. Removal supersedes
  suspend permanently and suppresses device access, including teardown
  register reads after absence. The Windows 98/Me PnP manager does not
  send IRP_MN_SURPRISE_REMOVAL; the portable removal event must be wired
  to a verified historical NDIS/OS notification or absence detection,
  not an assumed NT-only IRP.

The supplied booleans represent evidence from a future serialized
platform implementation, not operations performed by this code. In
particular, it must confirm DMA is stopped independently even after
physical removal, retire NDIS ownership before releasing memory, and
clean up failed partial initialization before reporting failure to the
shared core. The policy is not a loadable miniport, does not export
kernel ABI structures or call WDM/NDIS, and does not claim that the
RTL8111E can actually enumerate behind Win98 SE's PCIe bridges.

```sh
./build test-rtl8111e-win98se-pnp
WHP_DRIVER_PROFILE=rtl8111e ./build.sh test-fast
```

The next gate is authentic Win98 SE DDK NDIS 5.0 headers, import
libraries and target runtime verification, particularly assigned
resource acquisition, MMIO mapping, legacy IRQ registration, DMA
allocation/cache handling, and serialized callbacks. The Win95 INF
remains non-installable; no Win98 SE binding or .SYS is published.
The pinned LLVM smoke build verifies the new policy object as i386 COFF,
not as a valid Windows driver executable.

Primary references (version-specific restrictions, not a substitute
for the historical DDK):

- [Microsoft: NDIS versions](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/overview-of-ndis-versions)
- [Microsoft: IoIsWdmVersionAvailable version table](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-ioiswdmversionavailable)
- [Microsoft: WDM version differences](https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/differences-in-wdm-versions)
- [Microsoft: archived NdisMQueryAdapterResources](https://learn.microsoft.com/en-us/previous-versions/windows/hardware/network/ff553571(v=vs.85))
- [Microsoft: IRP_MN_SURPRISE_REMOVAL](https://learn.microsoft.com/en-us/windows-hardware/drivers/kernel/irp-mn-surprise-removal)


### NDIS 5 Ethernet OID reference and exact receive filtering

A Win98 SE miniport needs actual query/set handlers, not the NDIS 3.1
compile-only adapter's unconditional failure stubs. The new
`ndis50_ethernet.{h,c}` is a portable addressing/filter reference
implementation. The subset handles:

| OID | Operation |
| --- | --- |
| OID_GEN_SUPPORTED_LIST | Query the six implemented reference OIDs only |
| OID_GEN_CURRENT_PACKET_FILTER | Query or prepare a replacement mask |
| OID_802_3_PERMANENT_ADDRESS | Query hardware station address evidence |
| OID_802_3_CURRENT_ADDRESS | Query active station address evidence |
| OID_802_3_MULTICAST_LIST | Query or prepare a replacement list |
| OID_802_3_MAXIMUM_LIST_SIZE | Query the bounded 32-entry reference capacity |

NDIS supplies a combined multicast list and packet-filter mask; a set
replaces, rather than accumulates, previous state. Initialization accepts
no packets until a filter is selected. Destination decisions distinguish
directed, selected multicast, all multicast, broadcast and promiscuous
traffic independently. Broadcast is not accepted merely because all
multicast is enabled. A multicast hardware hash collision must not
admit an unselected group at the exact software indication boundary.
Permanent and active addresses can differ. No fabricated MAC/link state
or foreign traffic is admitted by the default filter.

Numeric OID and filter values match Microsoft's public ntddndis.h
definitions. The reference uses bytewise little-endian scalars, validates
fixed lengths, bounds address-list sizes, rejects non-group addresses,
and returns transferred/needed counts without partial query writes.
A set constructs a separate candidate; the eventual DDK-backed adapter
must commit it only after successful hardware programming, under its
serialization lock, and complete the actual NDIS request afterward.
On reset or resume it must restore (or explicitly reestablish) the
active filter before enabling receive indications. Invalid or unsupported
requests leave the prior state intact.

The model does **not** replace an authenticated NDIS 5.0 DDK header, define
actual NDIS_STATUS numeric values, implement MiniportQueryInformation/
MiniportSetInformation callbacks or claim a complete mandatory OID table.
In particular, link speed/status, media, frame bounds, statistics,
lookahead, physical receive programming and power OIDs still need
documented implementations. No .SYS or active INF is produced.

```sh
./build test-rtl8111e-ndis50-ethernet
WHP_DRIVER_PROFILE=rtl8111e ./build.sh test-fast
```

Tests cover all 32 combinations of Ethernet filter flags against six
destination categories (192 vectors), short/misaligned buffers, list
replacement/clear/capacity, and rejected transaction state. Pinned LLVM
CI additionally compiles a standalone i386 COFF policy object. These
are offline tests; real RTL8111E receive/DMA and Win98 SE loader remain
separate gates.

Primary sources:

- [Microsoft archived NDIS 5.x query callback](https://learn.microsoft.com/en-us/previous-versions/windows/hardware/network/ff550490(v=vs.85))
- [Microsoft packet-filter OID semantics](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/oid-gen-current-packet-filter)
- [Microsoft Ethernet multicast-list OID](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/oid-802-3-multicast-list)
- [Microsoft archived CE 5.0 packet-filter OID (semantic comparison, not Win98 ABI)](https://learn.microsoft.com/en-us/previous-versions/windows/embedded/aa448106(v=msdn.10))
- [Microsoft public ntddndis.h definitions (modern header, constants cross-check only)](https://github.com/microsoft/win32metadata/blob/main/generation/WinSDK/RecompiledIdlHeaders/shared/ntddndis.h)

## MS-DOS independent DMA foundation

Realtek's [PCIe download catalogue](https://www.realtek.com/Download/List?cate_id=584)
includes a legacy NDIS2 package (DASH GbE 1.54, 2019-05-29).
This is evidence that DOS networking is a meaningful target, not proof
of a specific RTL8111E revision, a defect in the vendor's driver, or
permission to reuse its implementation. NDIS 2 and packet-driver
interrupt interfaces are distinct from the Win95 NDIS 3 and Win98 SE
NDIS 5 interfaces. The new `dos_dma.c/.h` layer is independently
implemented and currently test-only.

A DOS driver cannot assume that segment:offset points to the physical
address seen by a PCI bus master. EMM386, QEMM, 386MAX and other V86
environments may remap memory. Microsoft's
[Virtual DMA Services PW0519](https://jeffpar.github.io/kbarchive/kb/093/Q93469/)
defines INT 4Bh AX=8103h/8104h, a 16-byte DDS and physical-address
lock/unlock results. Use a separately verified provider and independently
verify PCI bus-to-physical address identity. A bare real-mode route is
allowed only with positive evidence of identity mapping, not just an
absent VDS advertisement. Every path also requires caller-verified
ownership of a resident DOS conventional-memory allocation.

The initial candidate arena uses four 16-byte descriptors per direction
and eight 1536-byte normal-frame buffers inside roughly 13 KiB of
conventional memory. It checks the 16-bit segment limit, verified
conventional-memory upper bound, 32-bit physical address extents and
256-byte **physical** alignment for both rings. The descriptor alignment
is corroborated by the [Linux driver's hardware reference](https://github.com/torvalds/linux/blob/master/drivers/net/ethernet/realtek/r8169_main.c);
the small ring count is a proposed DOS policy, not a tested hardware
minimum. The arena only calculates offsets and does not allocate or
initialize descriptors. PCI bus-master DMA is not the ISA 8237 DMA
controller; the 64 KiB CPU segmentation bound is not a claim about a
PCIe DMA physical boundary.

VDS lock requests explicitly disallow automatic bounce allocation and
remapping for this long-lived arena. A shortened or different-region
successful result is quarantined, as is an unknown transport outcome.
A successful but unusable physical mapping holds the original DDS until
unlock. A failed unlock retains the original DDS and prevents freeing
the arena; neither DMA nor IRQ ownership may still be active when
releasing. No silent identity fallback, no optimistic success if the
provider refuses. The platform callback must implement the actual VDS
interrupt and preserve the provider's lifetime. The current tests use
only a simulated provider. No live lock, register access, PHY
initialization, DMA setup, interrupt hooks, or packets are issued.

```sh
./build test-rtl8111e-dos-dma
./build rtl8111e-dos-dma-build  # pinned OpenWatcom, test-only MZ
```

The first runs the portable C89 tests including every alignment, failed
lock/unlock, malformed mapping, segment boundaries, and above-4 GiB
overflow. The second compiles/links an independent real 16-bit ABI
fixture, executed in CI's simulated CPU; it is not installed or included
in the WHPPROBE release. Real DMA ownership, bus/IRQ resources, exact
Realtek XID/PHY firmware, reset/configuration sequencing, synchronization,
NDIS2/packet-driver binding and physical validation remain required
before a loadable network driver can be released.

### Qualitas 386MAX 8.03: bus versus CPU physical translation

A specific incompatibility is documented by the archived 386MAX source:
its VDS service ordinarily returns the **CPU** physical mapping outside
an INT 13h call. Disk BIOS calls can take a different translation path;
an Ethernet driver is not a disk BIOS caller. When a previous VDS
translation table is present, these addresses can differ. Sending an
ordinary otherwise-successful 8103h result directly to the RTL8111E
could consequently DMA into the wrong memory. This is a source-derived
risk, not a reproduced physical NIC crash.

The Qualitas provider reports VDS 1.1 (`AX=0101h`) and product
`BX=4560h`. It accepts a private bit 8 in the **lock** flags to request
the bus-physical mapping; standard VDS 1.0 reserves this bit. The
new `whp_dos_nic_dma_claim_386max` route selects `DX=010Ch`
(no bounce buffer, no automatic remap, explicit MAX bus address),
whereas the generic route remains `DX=000Ch`. The unlock call always
uses `DX=0000h`. Never probe the private bit on unidentified providers
or fake INT 13h activity to force the disk path. A 386MAX device name,
the shared QEMM compatibility response, or an advertised VDS revision
alone does not establish the live INT 4Bh provider.

The MAX-specific path additionally requires evidence of a stable
resident V86 allocation after MAX initialization and a verified bus
translation for this NIC. In the original implementation the
V86 branch skips the VMM page-lock routine; a successful VDS query is
not enough to guarantee a long-lived, unmovable allocation. A manager
reconfiguration, unload, Windows protected-mode transition, or
provider-chain change while the device is active is not allowed by this
policy. Stop DMA and drain IRQ callbacks before releasing the old
mapping and rediscover the environment.

| Scenario | Required behavior |
| --- | --- |
| Bare DOS with proven identity mapping | Standard direct route; no VDS needed |
| 386MAX 8.03, exact live provider and VDS 1.1, stable low DOS block | Explicit bus-physical request |
| 386MAX detected but VDS unavailable or another provider owns INT 4Bh | Do not issue MAX extension or assume identity |
| Noncontiguous MAX pages, VDS refusal or shortened result | Do not initialize NIC or borrow the shared bounce buffer |
| Driver installed before MAX, remapped conventional memory, EMS frame/UMB, or uncertain ownership | Reject this candidate arena until stable mapping verified |
| 386MAX NODMA, NOEMS/NOFRAME, altered DMA buffer size | Do not infer PCI bus identity or VDS readiness from profile options; inspect actual services |
| Windows DOS box / VCPI/DPMI transition | Separate environment and ownership validation required |

Qualitas's disk-controller documentation describes VDS or double
buffering for bus masters; its NOSCSI and BUSMASTER bypass instructions
are troubleshooting exceptions, not NIC fixes. Do not disable the
memory manager's DMA protection or use standard ISA DMA channel
translation calls for a PCI NIC. The model tests the MAX-specific
flag/no-fallback logic, provider identity and mapping evidence,
translated bus address, and unchanged unlock flags. No 386MAX
binary has been executed or physical real-world compatibility verified.

Source witnesses (archived Qualitas 8.03, source commit
`f743b78dc6732075e93909aeea368187125aefbe`; independent implementation):
- [VDS version and product](https://github.com/sudleyplace/386MAX/blob/f743b78dc6732075e93909aeea368187125aefbe/386MAX/QMAX_I4B.ASM#L582-L622)
- [Private bus-physical flag](https://github.com/sudleyplace/386MAX/blob/f743b78dc6732075e93909aeea368187125aefbe/INC/VDS.INC#L84-L91)
- [CPU/bus address selection](https://github.com/sudleyplace/386MAX/blob/f743b78dc6732075e93909aeea368187125aefbe/386MAX/QMAX_I4B.ASM#L2672-L2718)
- [Previous VDS table translation](https://github.com/sudleyplace/386MAX/blob/f743b78dc6732075e93909aeea368187125aefbe/386MAX/QMAX_I4B.ASM#L742-L759)
- [V86 versus protected-mode memory locking](https://github.com/sudleyplace/386MAX/blob/f743b78dc6732075e93909aeea368187125aefbe/386MAX/QMAX_I4B.ASM#L2719-L2783)
- [Qualitas busmaster compatibility guidance](https://github.com/sudleyplace/386MAX/blob/f743b78dc6732075e93909aeea368187125aefbe/LIB/README#L202-L241)
