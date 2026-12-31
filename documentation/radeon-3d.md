# Radeon HD 6410D hardware 3D skeleton

The first piece of a real 3D driver: starting the chip's command engine and
proving that it obeys.

**Status (2026-12-31):** works on a simulated engine. **It has never touched a
real Radeon, no driver calls it, and it draws nothing.** DirectX is still told
that there is no 3D hardware.

## What exists

| File in `drivers/display/radeon_hd_6410d/` | Job |
| --- | --- |
| `r3d_regs.h` | The register and command numbers in use, from AMD's MIT-licensed Linux code |
| `r3d_ring.c`, `r3d_ring.h` | The command ring: the queue between the processor and the 3D engine |
| `r3d_start.c`, `r3d_start.h` | Checks, start-up, self-test, stop |

One copy serves every OS. It is C89, it reaches the hardware only through three
functions the caller supplies, and it compiles for a VxD, for 32-bit Windows
and for the host.

## Start-up order

| Step | Writes to the chip? |
| --- | --- |
| 1. Check permits, PCI ID, firmware checksums, video memory and ring place | No |
| 2. Fill the ring memory and read it back | Video memory only |
| 3. Halt the engine and load its two firmware files | Yes |
| 4. Reset the engine and set up the ring | Yes |
| 5. Send two commands; the second must change a test register | Yes |

If step 1 fails, nothing has been written. If a later step fails, the engine is
halted again.

## Safety locks

`r3d_start()` refuses to run unless the caller states all three permits. No
code in this repo states them outside the tests.

| Permit | Meaning |
| --- | --- |
| Hardware ID | The PCI ID was read on the real computer |
| Power controller | The chip's RLC firmware is loaded and running |
| Way back | Recovery to `VGA.DRV` has been tested |

`r3d_may_report_direct3d()` is the only question DirectX code may ask. It
answers no until a "drawing tested" stage, which no code can reach yet.

## Tests

```sh
./build test-radeon-3d          # simulated engine; no Radeon needed
./build test-radeon-3d-linux <linux radeon folder> <SUMO2_pfp.bin> <SUMO2_me.bin>
```

| Test | Result |
| --- | --- |
| Comparison with Linux 6.12's own functions | All 2,525 register writes and both command blocks match |
| Simulated engine | 72 checks pass, including refusals, a hung engine and a long command stream |

The second test runs Linux's unmodified start-up functions beside ours. It
leaves out Linux's drawing defaults, which this skeleton does not send. It also
leaves out one extra write of ours, which pushes the ring out to video memory;
Linux keeps its ring in main memory instead. **That difference is untested.**

## Firmware

AMD's firmware is **not** in this repo. Its
[license](https://github.com/NXP/linux-firmware/blob/master/LICENSE.radeon)
allows sharing unchanged copies with its notice, and forbids disassembly.

| File | Words | CRC-32 | SHA-256 starts |
| --- | --- | --- | --- |
| `SUMO2_me.bin` | 1376 | `F28315C3` | `c38edbbb6512603e` |
| `SUMO2_pfp.bin` | 1120 | `C9A5B236` | `f01086b904bca541` |
| `SUMO_rlc.bin` | 768 | `2BC9BA35` | `d563d036d1c7be01` |

The driver checks the first two. The third belongs to the missing power
controller step.

## Still missing before a first triangle

In the order the work has to happen:

1. **Power controller (RLC).** Linux starts it before the command engine. Its
   register save list and buffers are not written here.
2. **Chip setup.** Tiling, pipe and thread limits, and AMD's recommended
   register values for this chip.
3. **Drawing defaults.** The "clear state" that Linux sends after start-up.
4. **Render target and one shader pair.** Draw one triangle to hidden memory
   and check its pixels with the processor.
5. **Memory manager** for textures and depth buffers.
6. **Shader generator.** Evergreen draws with shader programs, so the fixed
   functions of Direct3D 3 to 8 must be turned into shaders.
7. **Direct3D link.** Connect it to the DirectDraw half. vmhal9x's 3D code
   needs a Microsoft-copyrighted header, so this needs its own definitions; see
   [DirectX support](directx.md).

## Before any test on the HP

- Run `WHPPROBE /R` and `WHPPROBE /V` from plain DOS and keep the results.
- Finish steps 1 and 2 above. **Do not state the power controller permit just
  to try it: a wrong start can freeze the computer.**
- Use a spare disk, and test the way back to `VGA.DRV` first.

## Sources

- [AMD Evergreen instruction set](https://www.amd.com/content/dam/amd/en/documents/radeon-tech-docs/instruction-set-architectures/AMD_Evergreen-Family_Instruction_Set_Architecture.pdf)
- [Linux 6.12 radeon driver](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/radeon): `evergreen.c`, `evergreend.h`, `r600.c`, `rv770.c`, `radeon_ucode.h`
- [X.Org Radeon feature list](https://www.x.org/RadeonFeature/), which puts Sumo2 in the Evergreen family

AMD's "Evergreen/Northern Islands Acceleration" guide could not be downloaded
on 2026-12-31, so nothing here has been checked against it.
