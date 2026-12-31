# Radeon HD 6410D hardware 3D skeleton

The first piece of a real 3D driver: setting up the chip, starting its command
engine and proving that it obeys.

**Status (2026-12-31):** works on a simulated engine. **It has never touched a
real Radeon, no driver calls it, and it draws nothing.** DirectX is still told
that there is no 3D hardware.

## What exists

| File in `drivers/display/radeon_hd_6410d/` | Job |
| --- | --- |
| `r3d_chip.c` | Recommended values, chip limits, interrupts off, power controller, drawing defaults |
| `r3d_regs.h` | The register and command numbers in use, from AMD's MIT-licensed Linux code |
| `r3d_ring.c`, `r3d_ring.h` | The command ring: the queue between the processor and the 3D engine |
| `r3d_start.c`, `r3d_start.h` | Checks, start-up, self-test, stop |
| `r3d_tables.h` | The start-up values, generated from what Linux writes |

One copy serves every OS. It is C89, it reaches the hardware only through three
functions the caller supplies, and it compiles for a VxD, for 32-bit Windows
and for the host.

## Start-up order

| Step | Writes to the chip? |
| --- | --- |
| 1. Check permits, PCI ID, firmware checksums, video memory and ring place | No |
| 2. Fill the ring memory and read it back | Video memory only |
| 3. Write AMD's recommended values and this chip's limits | Yes |
| 4. Build two tables in video memory, start the power controller (RLC), turn interrupts off | Yes |
| 5. Halt the command engine and load its two firmware files | Yes |
| 6. Reset the engine and set up the ring | Yes |
| 7. Send the drawing defaults, then a command that must change a test register | Yes |

If step 1 fails, nothing has been written. If a later step fails, the engine is
halted again.

## Safety locks

`r3d_start()` refuses to run unless the caller states all three permits. No
code in this repo states them outside the tests.

| Permit | Meaning |
| --- | --- |
| Hardware ID | The PCI ID was read on the real computer |
| Registers seen | The real chip's registers were read and reviewed; see below |
| Way back | Recovery to `VGA.DRV` has been tested |

`r3d_may_report_direct3d()` is the only question DirectX code may ask. It
answers no until a "drawing tested" stage, which no code can reach yet.

## Tests

```sh
./build test-radeon-3d          # simulated engine; no Radeon needed
./build test-radeon-3d-linux <linux radeon folder> <SUMO2_pfp.bin> <SUMO2_me.bin> <SUMO_rlc.bin> [list]
```

| Test | Result |
| --- | --- |
| Comparison with Linux 6.12's own functions | All 4,483 register writes and all 80 KB of tables and commands match, from three starting states |
| Simulated engine | 93 checks pass, including refusals, a hung engine and a long command stream |

The second test runs Linux's unmodified start-up functions beside ours. It
leaves out one extra write of ours, which pushes the ring out to video memory;
Linux keeps its ring in main memory instead. **That difference is untested.**

## Register coverage (audited 2026-12-31)

Linux writes **455 different registers** to start 3D on this chip. The first
version of this skeleton wrote 23 of them. It now writes **412**.

| Group | Registers | State |
| --- | --- | --- |
| AMD's recommended values | 74 | Added |
| Chip setup: tiling, threads, stacks, buffers, render targets | 311 | Added |
| Command engine | 20 | Had it |
| Interrupts off | 20 | Added |
| Memory path | 26 | **Missing on purpose** |
| Page tables | 17 | **Missing on purpose** |
| Power controller | 10 | Added |

Some registers belong to two groups, so the rows add up to more than 455. Add
`list` to the Linux test to print the 43 missing ones.

- **Memory path:** Linux turns the picture off while it moves video memory. We
  leave memory where the BIOS put it, so the desktop stays on.
- **Page tables:** needed once textures live in main memory. The ring, tables
  and first pictures all fit in video memory.

### Registers outside the window

96 of these registers start at `28000h`. A card with a 128 KB register area
cannot reach them directly, and a plain write would go nowhere or somewhere
else. The skeleton now uses the chip's index and data registers (`0000h` and
`0004h`) for them, as Linux does. **Nothing else may use that pair at the same
time, including the video BIOS.** A driver must therefore hold off mode changes
during a call.

### Registers to read on the HP first

The "registers seen" permit needs these from the real computer. No tool in this
repo reads them yet.

| Register | Offset | Question it answers |
| --- | --- | --- |
| `CC_RB_BACKEND_DISABLE` | `98F4h` | Is the first render back end working? Linux assumes so on this chip |
| `CONFIG_MEMSIZE` | `5428h` | How much video memory is there? |
| `FUS_MC_VM_MD_L1_TLB0` to `2` | `265Ch` to `2664h` | How did the BIOS leave address translation? |
| `GRBM_STATUS`, `SRBM_STATUS` | `8010h`, `0E50h` | Is the chip idle and answering? |
| `MC_VM_FB_LOCATION` | `2024h` | Where does the chip see video memory? |
| `MC_VM_SYSTEM_APERTURE` low, high, default | `2034h`, `2038h`, `203Ch` | Can the engine reach all of it? |
| `RLC_CNTL` | `3F00h` | Did the BIOS already start the power controller? |
| `VM_CONTEXT0_CNTL` | `1410h` | Are page tables off, as this skeleton expects? |

## Firmware

AMD's firmware is **not** in this repo. Its
[license](https://github.com/NXP/linux-firmware/blob/master/LICENSE.radeon)
allows sharing unchanged copies with its notice, and forbids disassembly.

| File | Words | CRC-32 | SHA-256 starts |
| --- | --- | --- | --- |
| `SUMO2_me.bin` | 1376 | `F28315C3` | `c38edbbb6512603e` |
| `SUMO2_pfp.bin` | 1120 | `C9A5B236` | `f01086b904bca541` |
| `SUMO_rlc.bin` | 768 | `2BC9BA35` | `d563d036d1c7be01` |

The driver checks all three before it writes anything.

## Still missing before a first triangle

In the order the work has to happen:

1. **Register survey.** A DOS tool that reads the registers listed above.
2. **Render target and one shader pair.** Draw one triangle to hidden memory
   and check its pixels with the processor.
3. **Memory manager** for textures and depth buffers, then page tables.
4. **Shader generator.** Evergreen draws with shader programs, so the fixed
   functions of OpenGL 1.1 and Direct3D 3 to 8 must be turned into shaders. One
   generator can serve both.
5. **OpenGL link.** A Windows OpenGL driver file on top of step 4. Its header is
   MIT licensed; see [OpenGL support](opengl.md).
6. **Direct3D link.** Connect it to the DirectDraw half. vmhal9x's 3D code
   needs a Microsoft-copyrighted header, so this needs its own definitions; see
   [DirectX support](directx.md).

## Before any test on the HP

- Run `WHPPROBE /R` and `WHPPROBE /V` from plain DOS and keep the results.
- Read and review the registers above. **Do not state a permit just to try it:
  a wrong start can freeze the computer.**
- Use a spare disk, and test the way back to `VGA.DRV` first.

## Sources

- [AMD Evergreen instruction set](https://www.amd.com/content/dam/amd/en/documents/radeon-tech-docs/instruction-set-architectures/AMD_Evergreen-Family_Instruction_Set_Architecture.pdf)
- [Linux 6.12 radeon driver](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/radeon): `evergreen.c`, `evergreend.h`, `r600.c`, `rv770.c`, `radeon_ucode.h`, `clearstate_evergreen.h`, `evergreen_blit_shaders.h`
- [X.Org Radeon feature list](https://www.x.org/RadeonFeature/), which puts Sumo2 in the Evergreen family

AMD's "Evergreen/Northern Islands Acceleration" guide could not be downloaded
on 2026-12-31, so nothing here has been checked against it.
