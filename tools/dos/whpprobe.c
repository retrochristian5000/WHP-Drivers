/* WHPPROBE.EXE: read-only DOS system inventory (PCI + BIOS legacy).
 * A DOS utility, NOT a TSR, ISA auto-detect driver, PCI.VXD or NDIS driver.
 * No direct CF8/CFC PCI access, MMIO, bus-master enabling or config writes.
 */
#ifndef __WATCOMC__
#error "Build this DOS entry point with OpenWatcom 16-bit wcc"
#endif
#include <i86.h>
#include <conio.h>
#include <io.h>
#include <stdio.h>
#include <string.h>
#include "pci_bios_read.h"
#include "pci_bridge.h"
#include "pci_dos_memory.h"
#include "memory_survey.h"
#include "a20.h"
#include "e820.h"
#include "ata_probe.h"
#include "xms.h"
#include "ems.h"
#include "memmgr.h"
#include "dpmi.h"
#include "pci_config_report.h"
#include "probe_menu.h"
#include "menu_dos.h"
#include "acpi_scan.h"
#include "vesa_report.h"
#include "../../common/whp_edid.h"
#include "../../drivers/display/radeon_hd_6410d/atom_ports.h"
#include "amd12_topology.h"
#include "rtl8111e.h"
#include "dos_version.h"
#include "stacks.h"
#include "buffers.h"
#include "lastdrive.h"
#include "himem.h"
#include "vcache.h"
#include "config_sys.h"
#include "legacy_bios.h"
#include "identity.h" /* storage mode evidence only */
#include "pci_snapshot.h" /* Intel PIIX3 evidence, not ATA port I/O */
#include "pci_hci.h" /* USB HCI evidence only */
#include "hda_report.h"
#include "../probe/probe_scope.h"

/* Zero until an interactive text screen is opened. */
static struct whp_menu_screen menu_screen;
static int menu_room(unsigned int wide, unsigned int narrow, const char *title);

static uint8_t config_bytes[WHP_PCI95_BIOS_CONFIG_SIZE];
static struct whp_pci95_bridge bridge_info;
static struct whp_amd12_pcie_port_info root_info;
static struct whp_rtl8111e_pci_snapshot nic_info;
static struct whp_storage_pci_identity storage_info;
static struct whp_piix3_ide_snapshot piix3_info;
static struct whp_usb_pci_hci usb_info;
static struct whp_pci_dos_bar pci_bar;

static int bios_word(void *ctx, uint8_t bus, uint8_t devfn,
                     uint8_t offset, uint16_t *value)
{
    union REGS inregs, outregs;
    (void)ctx;
    memset(&inregs, 0, sizeof(inregs));
    memset(&outregs, 0, sizeof(outregs));
    inregs.w.ax = 0xb109u; /* PCI BIOS read configuration WORD. */
    inregs.h.bh = bus;
    inregs.h.bl = devfn;
    inregs.w.di = offset;
    int86(0x1a, &inregs, &outregs);
    if (outregs.w.cflag || outregs.h.ah != 0u)
        return outregs.h.ah == 0x86u ? 0 : -1;
    *value = outregs.w.cx;
    return 1;
}

static int pci_bios_installed(unsigned int *last_bus,
                              unsigned int *version)
{
    union REGS inregs, outregs;
    memset(&inregs, 0, sizeof(inregs));
    memset(&outregs, 0, sizeof(outregs));
    inregs.w.ax = 0xb101u; /* PCI BIOS installation check. */
    int86(0x1a, &inregs, &outregs);
    /* 16-bit int86 gives DX's low half of the 32-bit 'PCI ' signature.
     * Verify only the accessible half (0x4350), status and BCD version.
     * This is an availability preflight, not an authentication method.
     */
    if (outregs.w.cflag || outregs.h.ah != 0u ||
        outregs.w.dx != 0x4350u || outregs.w.bx < 0x0200u)
        return 0;
    *last_bus = (unsigned int)outregs.h.cl;
    *version = (unsigned int)outregs.w.bx;
    return 1;
}

/* Explicit, single-target probe only. Require real mode, unique
 * compatibility channel identity, actual PIIX3 IDETIM enable and BME off.
 * PCI observations alone never authorize native/AHCI/RAID port access. */
static int report_ata(const char *target)
{
    struct whp_pci95_bios_reader reader;
    struct whp_piix3_ide_snapshot chosen, candidate;
    struct whp_ata_io io;
    uint16_t words[256];
    unsigned int last, version, bus, dev, fn, multi, channel, drive, owners = 0;
    enum whp_pci95_bios_result read_result;
    enum whp_ata_result result;

    if (strlen(target) != 2u ||
        (target[0] != 'P' && target[0] != 'S') ||
        (target[1] != '0' && target[1] != '1')) {
        puts("Use /ATA P0, P1, S0 or S1 in standalone real-mode DOS.");
        return 2;
    }
    if (!whp_ata_dos_real_mode() || !pci_bios_installed(&last, &version)) {
        puts("ATA port probe refused: real mode and PCI BIOS required.");
        return 1;
    }
    channel = target[0] == 'S';
    drive = (unsigned int)(target[1] - '0');
    reader.read_word = bios_word;
    reader.context = 0;
    memset(&chosen, 0, sizeof(chosen));
    for (bus = 0; bus <= last; ++bus) {
        for (dev = 0; dev < 32u; ++dev) {
            multi = 0;
            for (fn = 0; fn < 8u; ++fn) {
                if (fn && !multi)
                    break;
                read_result = whp_pci95_bios_read_config(&reader, (uint8_t)bus,
                    (uint8_t)(dev * 8u + fn), config_bytes, 64u);
                if (read_result == WHP_PCI95_BIOS_NO_DEVICE) {
                    if (!fn)
                        break;
                    continue;
                }
                if (read_result != WHP_PCI95_BIOS_OK) {
                    puts("ATA port probe refused: incomplete PCI inventory.");
                    return 1;
                }
                if (!fn)
                    multi = config_bytes[14] & 0x80u;
                if (config_bytes[11] != 1u || config_bytes[10] != 1u ||
                    !(config_bytes[4] & 1u) ||
                    (config_bytes[9] & (1u << (channel * 2u))))
                    continue;
                ++owners;
                if (whp_piix3_ide_decode(config_bytes, 64u, &candidate)) {
                    read_result = whp_pci95_bios_read_config(&reader, (uint8_t)bus,
                        (uint8_t)(dev * 8u + fn), config_bytes, 256u);
                    if (read_result == WHP_PCI95_BIOS_OK &&
                        whp_piix3_ide_decode(config_bytes, 256u, &candidate))
                        chosen = candidate;
                }
            }
        }
    }
    if (owners != 1u || !chosen.class_contract_ok || chosen.bus_master_enabled ||
        chosen.channel[channel].expected_decode != WHP_PIIX3_DECODE_ENABLED) {
        puts("ATA port probe refused: no unique idle-policy PIIX3 channel.");
        puts("Use /ATAFILE with a captured IDENTIFY block instead.");
        return 1;
    }
    puts("Explicit ATA IDENTIFY; no media read/write, reset or DMA.");
    puts("Run only with exclusive controller access (no disk TSRs).");
    whp_ata_dos_io(&io);
    result = whp_ata_identify(&io, chosen.channel[channel].command_port,
                             chosen.channel[channel].control_port, drive, words);
    if (result == WHP_ATA_DISK || result == WHP_ATA_PACKET)
        return whp_ata_report(stdout, words, result) ? 0 : 1;
    printf("ATA probe did not complete (status %u). Versions unknown.\n",
           (unsigned int)result);
    return 1;
}

static int report_ata_file(const char *path)
{
    FILE *input = fopen(path, "rb");
    int result;
    if (!input || isatty(fileno(input))) {
        if (input)
            fclose(input);
        puts("Cannot read captured IDENTIFY file.");
        return 1;
    }
    result = whp_ata_file(input, stdout);
    fclose(input);
    return result;
}

static int report_vcache(int argc, char **argv)
{
    FILE *input;
    enum whp_windows_profile profile = WHP_WIN_UNKNOWN;
    uint32_t ram_mib = 0;
    int result;
    if (argc < 3 || argc > 5 ||
        (argc >= 4 && !whp_vcache_profile(argv[3], &profile)) ||
        (argc == 5 && !whp_vcache_ram(argv[4], &ram_mib))) {
        puts("Use /VCACHE path [95|98|98SE|ME|WFW311|UNKNOWN] [RAM_MiB].");
        return 2;
    }
    input = fopen(argv[2], "rb");
    if (!input || isatty(fileno(input))) {
        if (input)
            fclose(input);
        puts("Cannot read SYSTEM.INI file. No recommendation.");
        return 1;
    }
    result = whp_vcache_report(input, stdout, profile, ram_mib);
    fclose(input);
    return result;
}

static void print_caps(const char *label, int status, unsigned int pcie)
{
    if (status == 1) {
        if (pcie)
            printf("    %s: PCIe capability at %02Xh (not OS support)\n", label, pcie);
        else
            printf("    %s: complete; no PCIe capability in standard list\n", label);
    } else if (status == 2) {
        printf("    %s: capability chain incomplete; unknown\n", label);
    } else if (status == 3) {
        printf("    %s: capability chain malformed; unknown\n", label);
    } else {
        printf("    %s: no standard capability list advertised\n", label);
    }
}

/* INT 11h equipment bits and the BIOS Data Area at 0040:0000 are
 * read-only historical resources; neither discovers physical ISA slots.
 * Read only the first seven BDA words (COM1-4 and LPT1-3).
 */
static int probe_legacy_bios(int with_serial_status)
{
    union REGS inregs, outregs;
    struct whp_dos_legacy_snapshot snapshot;
    struct whp_dos_legacy_report report;
    const volatile unsigned short __far *bda;
    unsigned int i;

    memset(&inregs, 0, sizeof(inregs));
    memset(&outregs, 0, sizeof(outregs));
    memset(&snapshot, 0, sizeof(snapshot));
    int86(0x11, &inregs, &outregs);
    snapshot.equipment = (uint16_t)outregs.w.ax;
    bda = (const volatile unsigned short __far *)MK_FP(0x0040u, 0x0000u);
    for (i = 0u; i < WHP_DOS_BDA_COM_PORTS; ++i)
        snapshot.com_base[i] = (uint16_t)bda[i];
    for (i = 0u; i < WHP_DOS_BDA_LPT_PORTS; ++i)
        snapshot.lpt_base[i] = (uint16_t)bda[4u + i];

    if (!whp_dos_legacy_decode(&snapshot, &report)) {
        puts("Legacy BIOS equipment decoding unavailable.");
        return 1;
    }
    printf("WHPPROBE: BIOS legacy equipment word=%04Xh (not ISA-card detection)\n",
           (unsigned int)report.equipment);
    printf("    BIOS flags: serial=%u parallel=%u floppy=%u math=%u game=%u video-code=%u\n",
           report.bios_serial_count, report.bios_parallel_count,
           report.bios_floppy_count, report.bios_fpu_present,
           report.bios_game_port_reported, report.bios_video_mode_code);
    printf("    COM: %u BDA address(es), %u INT 11h serial flag(s)\n",
           whp_dos_com_listed_count(&report), report.bios_serial_count);
    if (whp_dos_com_listed_count(&report) != report.bios_serial_count)
        puts("    WARNING: BIOS serial count and BDA addresses disagree.");
    if (report.bios_serial_count > WHP_DOS_BDA_COM_PORTS)
        puts("    BIOS serial count exceeds four standard BDA slots.");
    if (!menu_room(8u, 16u, "BIOS serial ports"))
        return 0;
    for (i = 0u; i < WHP_DOS_BDA_COM_PORTS; ++i) {
        if (report.com_base[i] == 0u) {
            printf("    COM%u: no BIOS BDA address (presence unknown)\n", i + 1u);
            continue;
        }
        printf("    BIOS COM%u base=%04Xh (firmware claim; no port I/O)\n",
               i + 1u, (unsigned int)report.com_base[i]);
        if (whp_dos_com_base_conflict(&report, i))
            puts("      WARNING: BDA address also assigned to another COM number.");
    }
    if (!menu_room(4u, 8u, "BIOS parallel ports"))
        return 0;
    for (i = 0u; i < WHP_DOS_BDA_LPT_PORTS; ++i)
        if (report.lpt_base[i] != 0u)
            printf("    BIOS LPT%u base=%04Xh (I/O not accessed)\n",
                   i + 1u, (unsigned int)report.lpt_base[i]);
    if (with_serial_status) {
        if (!menu_room(7u, 14u, "BIOS COM status"))
            return 0;
        puts("    INT 14h AH=03h BIOS serial status (not UART identification):");
        puts("    CAUTION: BIOS reads may acknowledge latched UART status flags.");
        for (i = 0u; i < WHP_DOS_BDA_COM_PORTS; ++i) {
            unsigned int base = (unsigned int)report.com_base[i];
            if (base == 0u)
                continue;
            if (whp_dos_com_base_conflict(&report, i) ||
                base < 0x0100u || base > 0xfff8u || (base & 7u) != 0u) {
                printf("    COM%u: status skipped (shared or unusual BDA base)\n",
                       i + 1u);
                continue;
            }
            memset(&inregs, 0, sizeof(inregs));
            memset(&outregs, 0, sizeof(outregs));
            inregs.h.ah = 0x03u; /* BIOS status only, no init/receive/send. */
            inregs.w.dx = (unsigned short)i; /* COM1=0 through COM4=3. */
            int86(0x14, &inregs, &outregs);
            printf("    COM%u: BIOS line=%02Xh modem=%02Xh"
                   " (no working UART confirmed)\n",
                   i + 1u, (unsigned int)outregs.h.ah,
                   (unsigned int)outregs.h.al);
        }
    }
    puts("    ISA PnP card identity, IRQ/DMA allocation and physical slots unverified.");
    return 1;
}

/* INT 21h/4452h requires carry set on entry. OpenWatcom int86 clears
 * the input flags, so use intrf and supply the caller's segments.
 */
static enum whp_dos_family_hint probe_dos_family(struct whp_dos_version *dos,
                                                 unsigned int oem,
                                                 unsigned int *dr_ax)
{
    struct SREGS segments;
    union REGPACK regs;

    segread(&segments);
    memset(&regs, 0, sizeof(regs));
    regs.w.ds = segments.ds;
    regs.w.es = segments.es;
    regs.w.ax = 0x4452u;
    regs.w.flags = INTR_CF;
    intrf(0x21, &regs);
    *dr_ax = regs.w.ax;
    return whp_dos_version_refine(dos, oem, regs.w.flags & INTR_CF, *dr_ax);
}

/* Version reporting is separate from PCI BIOS availability and must
 * never enable FAT32, long filename or protected-mode calls by itself.
 */
static enum whp_dos_family_hint sample_dos_version(struct whp_dos_version *dos,
                                                   unsigned int *oem,
                                                   unsigned int *dr_ax)
{
    union REGS inregs, outregs;
    unsigned int reported_major, reported_minor, true_major, true_minor;
    int true_valid;

    memset(&inregs, 0, sizeof(inregs));
    memset(&outregs, 0, sizeof(outregs));
    inregs.w.ax = 0x3000u; /* Request OEM byte in BH as well as version. */
    int86(0x21, &inregs, &outregs);
    reported_major = outregs.h.al;
    reported_minor = outregs.h.ah;
    *oem = outregs.h.bh;

    memset(&inregs, 0, sizeof(inregs));
    memset(&outregs, 0, sizeof(outregs));
    inregs.w.ax = 0x3306u; /* DOS 5+ true version where available. */
    int86(0x21, &inregs, &outregs);
    true_major = outregs.h.bl;
    true_minor = outregs.h.bh;
    true_valid = !outregs.w.cflag && outregs.h.al != 0xffu &&
                 true_major >= 5u && true_minor < 100u;

    whp_dos_version_classify(reported_major, reported_minor, true_valid,
                             true_major, true_minor, dos);
    return probe_dos_family(dos, *oem, dr_ax);
}

static void report_dos_version(void)
{
    struct whp_dos_version dos;
    enum whp_dos_family_hint family;
    unsigned int oem, dr_ax;

    family = sample_dos_version(&dos, &oem, &dr_ax);
    printf("WHPPROBE: reported DOS %u.%02u", (unsigned int)dos.reported_major,
           (unsigned int)dos.reported_minor);
    if (dos.true_known)
        printf("; 3306h version %u.%02u\n", (unsigned int)dos.true_major,
               (unsigned int)dos.true_minor);
    else
        puts("; 3306h version unavailable");

    printf("DOS OEM %02Xh: ", oem);
    switch (family) {
    case WHP_DOS_HINT_DR_BDOS:
        printf("DR-DOS family (4452h returned AX=%04Xh).\n", dr_ax);
        break;
    case WHP_DOS_HINT_DR_OEM:
        puts("DR-DOS/Novell OEM hint only.");
        break;
    case WHP_DOS_HINT_FREEDOS_OEM:
        puts("FreeDOS OEM hint only.");
        break;
    case WHP_DOS_HINT_MS_OEM:
        puts("MS-DOS OEM hint only.");
        break;
    default:
        puts("kernel family unverified.");
        break;
    }

    switch (dos.profile) {
    case WHP_DOS_PROFILE_622:
        puts("MS-DOS 6.22 reference: legacy 8.3/FAT12/FAT16.");
        break;
    case WHP_DOS_PROFILE_700:
        puts("MS-DOS 7.00 reference: do not assume native FAT32 support.");
        break;
    case WHP_DOS_PROFILE_710:
        puts("MS-DOS 7.10 reference: FAT32 possible, LFN APIs still require probing.");
        break;
    default:
        puts("DOS API profile unknown/other: no extended APIs assumed.");
        break;
    }
    puts("PCI BIOS discovery is independent of DOS filesystem services.");
}


/* Return a DOS drive number, or zero rather than guessing C: or the
 * current directory. Kept separate for simulated INT 21h tests. */
unsigned int whp_stacks_boot_drive(void)
{
    union REGS inregs, outregs;
    memset(&inregs, 0, sizeof(inregs));
    inregs.w.ax = 0x3305u;
    int86(0x21, &inregs, &outregs);
    if (outregs.w.cflag || outregs.h.al == 0xffu ||
        outregs.h.dl < 1u || outregs.h.dl > 26u)
        return 0;
    return outregs.h.dl;
}

static int report_config(const char *path, enum whp_config_key key)
{
    char boot_file[] = "?:\\CONFIG.SYS";
    struct whp_dos_version dos;
    unsigned int drive, oem, dr_ax;
    FILE *input;
    int result;

    if (!path) {
        drive = whp_stacks_boot_drive();
        if (!drive) {
            printf("Boot drive unknown. Use WHPPROBE /%s path-to-file.\n",
                   whp_config_name(key));
            return 1;
        }
        boot_file[0] = (char)('A' + drive - 1u);
        path = boot_file;
        printf("Boot drive candidate: %s\n", path);
    } else {
        puts("Checking supplied file against the running DOS profile.");
    }
    input = fopen(path, "rb");
    if (!input || isatty(fileno(input))) {
        if (input)
            fclose(input);
        puts("Cannot read a configuration file. No setting assumed.");
        return 1;
    }
    sample_dos_version(&dos, &oem, &dr_ax);
    if (key == WHP_CONFIG_HIMEM)
        result = whp_himem_report(input, stdout, dos.profile);
    else if (key == WHP_CONFIG_LASTDRIVE)
        result = whp_lastdrive_report(input, stdout, dos.profile);
    else if (key == WHP_CONFIG_BUFFERS)
        result = whp_buffers_report(input, stdout, dos.profile);
    else
        result = whp_stacks_report(input, stdout, dos.profile);
    fclose(input);
    return result;
}

/* INT 12h reports a firmware conventional-memory boundary, not free RAM.
 * No DOS allocator, upper-memory manager, or physical memory mapping calls.
 */
static unsigned int bios_conventional_memory_kb(void)
{
    union REGS inregs, outregs;
    memset(&inregs, 0, sizeof(inregs));
    memset(&outregs, 0, sizeof(outregs));
    int86(0x12, &inregs, &outregs);
    if (outregs.w.ax < 64u || outregs.w.ax > 1024u)
        return 0u;
    return (unsigned int)outregs.w.ax;
}

/* DOS sees a segmented address view, not necessarily actual physical
 * memory under a virtual DOS machine. The scanner admits only legacy
 * firmware windows and never follows the discovered table pointers. */
static int acpi_read_byte(void *context, uint32_t address, uint8_t *value)
{
    const volatile uint8_t __far *p;
    (void)context;
    if (address >= 0x100000UL)
        return -1;
    p = (const volatile uint8_t __far *)MK_FP(
        (unsigned int)(address >> 4), (unsigned int)(address & 15u));
    *value = *p;
    return 0;
}

/* Video BIOS questions only. No mode is set and no state is changed. */
static uint8_t vesa_block[WHP_VESA_CONTROLLER_BYTES];
static uint16_t vesa_modes[256];

static unsigned int vesa_call(unsigned int ax, unsigned int *bx,
                              unsigned int cx, int with_buffer)
{
    union REGS inregs, outregs;
    struct SREGS segregs;
    memset(&inregs, 0, sizeof(inregs));
    memset(&outregs, 0, sizeof(outregs));
    memset(&segregs, 0, sizeof(segregs));
    segread(&segregs);
    inregs.w.ax = ax;
    inregs.w.bx = *bx;
    inregs.w.cx = cx;
    if (with_buffer) {
        void __far *buffer = (void __far *)vesa_block;
        segregs.es = FP_SEG(buffer);
        inregs.w.di = FP_OFF(buffer);
    } else {
        segregs.es = 0u;
    }
    int86x(0x10, &inregs, &outregs, &segregs);
    *bx = outregs.w.bx;
    return outregs.w.ax;
}

static void report_vesa_monitor(void)
{
    struct whp_edid_base edid;
    unsigned int bx = 0u;
    if (vesa_call(0x4f15u, &bx, 0u, 0) != 0x004fu) {
        puts("    Monitor data (EDID): not offered by this BIOS");
        return;
    }
    memset(vesa_block, 0, sizeof(vesa_block));
    bx = 1u; /* read the first block */
    if (vesa_call(0x4f15u, &bx, 0u, 1) != 0x004fu ||
        whp_edid_parse_base(vesa_block, WHP_EDID_BASE_BYTES, &edid) !=
            WHP_EDID_OK) {
        puts("    Monitor data (EDID): offered, but no valid block was read");
        return;
    }
    printf("    Monitor data (EDID): valid, version %u.%u, %s input\n",
           (unsigned int)edid.edid_version, (unsigned int)edid.edid_revision,
           edid.digital_input ? "digital" : "analog");
    if (edid.has_detailed_timing)
        printf("    Monitor's first timing: %ux%u at %lu kHz\n",
               (unsigned int)edid.h_active, (unsigned int)edid.v_active,
               (unsigned long)edid.pixel_clock_khz);
}

/* The BIOS copy that the computer keeps at C0000h. Plain memory reads. */
static uint8_t video_bios_byte(void *context, uint32_t offset)
{
    uint8_t value = 0u;
    acpi_read_byte(context, 0xC0000UL + offset, &value);
    return value;
}

static int report_video_ports(void)
{
    static const char *const refused[] = {
        "", "Its port table is damaged or cut short.",
        "No video BIOS at C0000h (normal after a pure UEFI start).",
        "It is an AMD BIOS, but holds no port table.",
        "It is not an AMD video BIOS of this kind.",
        "It lists more ports than this tool can hold."
    };
    static struct whp_atom_ports ports;
    enum whp_atom_result result;
    unsigned int i, dvi = 0u;

    puts("WHPPROBE: video ports listed in the video BIOS (memory reads only)");
    result = whp_atom_read_ports(video_bios_byte, 0, 0x10000UL, &ports);
    if (ports.vendor)
        printf("    Video BIOS made for PCI %04X:%04X\n",
               (unsigned int)ports.vendor, (unsigned int)ports.device);
    if (result != WHP_ATOM_OK) {
        printf("    %s\n", refused[result]);
        return 1;
    }
    for (i = 0u; i < ports.count; ++i) {
        const struct whp_atom_port *port = &ports.port[i];
        printf("    %u. %s, from %s\n", i + 1u,
               whp_atom_connector_name(port->connector),
               whp_atom_output_name(port->output));
        printf("       Converted on the way: %s\n",
               whp_atom_converter_name(port->converter));
        if (whp_atom_is_dvi(port)) {
            uint32_t limit = whp_atom_dvi_limit_khz(port);
            if (limit)
                printf("       Digital limit: %lu MHz pixel clock\n",
                       (unsigned long)(limit / 1000UL));
            else
                puts("       Analog way, on the 4 pins around the flat blade");
        }
        if (port->plug)
            printf("       Plug-detect signal: %u\n", (unsigned int)port->plug);
        else
            puts("       Plug-detect signal: none listed");
        printf("       IDs: %04X %04X %04X %04X, monitor data ",
               (unsigned int)port->connector, (unsigned int)port->output,
               (unsigned int)port->converter, (unsigned int)port->device);
        if (port->has_ddc)
            printf("%02Xh\n", (unsigned int)port->ddc);
        else
            puts("not listed");
        if (whp_atom_is_dvi(port) && !whp_atom_is_analog(port) && !port->converter)
            ++dvi;
    }
    printf("    %u way(s) out; %u DVI, digital, straight from the graphics chip\n",
           ports.count, dvi);
    puts("    This shows the wiring, not which monitor is plugged in.");
    return 0;
}

static int report_vesa(void)
{
    struct whp_vesa_controller info;
    struct whp_vesa_mode mode;
    const uint16_t __far *list;
    unsigned int bx, count = 0u, i, linear = 0u, usable = 0u;
    int complete = 0;

    puts("WHPPROBE: VESA video BIOS report (questions only, no mode set)");
    memset(vesa_block, 0, sizeof(vesa_block));
    memcpy(vesa_block, "VBE2", 4);
    bx = 0u;
    if (vesa_call(0x4f00u, &bx, 0u, 1) != 0x004fu ||
        !whp_vesa_read_controller(vesa_block, sizeof(vesa_block), &info)) {
        puts("    No VESA BIOS answered.");
        return 1;
    }
    printf("    VESA version %u.%u; video memory %lu KiB; capabilities %08lXh\n",
           (unsigned int)(info.version >> 8), (unsigned int)(info.version & 0xffu),
           (unsigned long)info.memory_64k * 64UL,
           (unsigned long)info.capabilities);
    /* Copy the list now: it may lie in the buffer that later calls reuse. */
    list = (const uint16_t __far *)MK_FP(info.list_segment, info.list_offset);
    while (count < sizeof(vesa_modes) / sizeof(vesa_modes[0])) {
        if (list[count] == 0xffffu) {
            complete = 1;
            break;
        }
        vesa_modes[count] = list[count];
        ++count;
    }
    puts("    Linear framebuffer modes (number, size, depth, line, address):");
    for (i = 0u; i < count; ++i) {
        memset(vesa_block, 0, sizeof(vesa_block));
        bx = 0u;
        if (vesa_call(0x4f01u, &bx, vesa_modes[i], 1) != 0x004fu ||
            !whp_vesa_read_mode(&info, vesa_modes[i], vesa_block,
                                WHP_VESA_MODE_BYTES, &mode))
            continue;
        ++linear;
        printf("    %04Xh %4ux%-4u %2u-bit %5u %08lXh%s%s%s%s\n",
               (unsigned int)mode.number, (unsigned int)mode.width,
               (unsigned int)mode.height, (unsigned int)mode.bpp,
               (unsigned int)mode.linear_line, (unsigned long)mode.address,
               mode.notes & WHP_VESA_NOTE_NO_ADDRESS ? " NO-ADDRESS" : "",
               mode.notes & WHP_VESA_NOTE_LINE_DIFFERS ? " LINE-DIFFERS" : "",
               mode.notes & WHP_VESA_NOTE_COLORS ? " COLOR-LAYOUT" : "",
               mode.notes & WHP_VESA_NOTE_TOO_BIG ? " TOO-BIG" : "");
        /* The driver copes with a different line length, not with these. */
        if (!(mode.notes & (WHP_VESA_NOTE_NO_ADDRESS | WHP_VESA_NOTE_COLORS |
                            WHP_VESA_NOTE_TOO_BIG)))
            ++usable;
    }
    printf("    %u mode(s) listed, %u linear, %u usable by the driver\n",
           count, linear, usable);
    if (!complete)
        puts("    WARNING: mode list has no end marker in 256 entries.");
    bx = 0u;
    printf("    32-bit BIOS table (4F0Ah): %s\n",
           vesa_call(0x4f0au, &bx, 0u, 0) == 0x004fu ? "offered" : "not offered");
    bx = 0u;
    printf("    Monitor power saving (4F10h): %s\n",
           vesa_call(0x4f10u, &bx, 0u, 0) == 0x004fu ? "offered" : "not offered");
    report_vesa_monitor();
    printf("    Windows 98 SE display driver needs VESA 2.0 and a linear mode: %s\n",
           info.version >= 0x0200u && usable ? "met" : "NOT met");
    puts("    This does not prove that a Windows driver will work.");
    return 0;
}

static int report_acpi(void)
{
    const volatile unsigned short __far *bda;
    struct whp_acpi_scan result;
    bda = (const volatile unsigned short __far *)MK_FP(0x0040u, 0x000eu);
    whp_acpi_scan_legacy(acpi_read_byte, 0, (unsigned int)*bda,
                         bios_conventional_memory_kb(), &result);
    puts("WHPPROBE: ACPI legacy firmware scan (DOS-visible memory)");
    if (!result.ebda_scanned)
        puts("    EBDA skipped: BDA/INT 12h bounds not credible.");
    if (result.found) {
        printf("    Valid RSDP checksum in %s at %05lXh; revision=%u length=%lu\n",
               result.address >= 0xe0000UL ? "BIOS ROM window" : "EBDA",
               (unsigned long)result.address, result.revision,
               (unsigned long)result.length);
        printf("    RSDT pointer=%08lXh (not dereferenced)\n",
               (unsigned long)result.rsdt);
        if (result.revision >= 2u)
            printf("    XSDT pointer=%08lX%08lXh (not dereferenced)\n",
                   (unsigned long)result.xsdt_high,
                   (unsigned long)result.xsdt_low);
        if (!result.rsdt && !result.xsdt_low && !result.xsdt_high)
            puts("    WARNING: no root table address supplied.");
    } else {
        puts("    No checksum-valid RSDP found in scanned legacy windows.");
    }
    if (!menu_room(4u, 8u, "ACPI scan notes"))
        return -1;
    if (result.rejected)
        printf("    Rejected %u malformed or out-of-window candidate(s).\n",
               result.rejected);
    if (result.unreadable)
        puts("    Some firmware bytes unavailable; scan incomplete.");
    puts("    UEFI-only tables, table contents and OS ACPI activation unverified.");
    puts("    No ACPI registers, AML methods or power state changes attempted.");
    return result.found ? 0 : 1;
}

static void print_memory_window(const char *kind, uint64_t base,
                                uint64_t limit, unsigned int conventional_kb,
                                int memory_decode_enabled)
{
    unsigned int flags = whp_pci_dos_window_flags(
        base, limit, conventional_kb, memory_decode_enabled);
    if (!(flags & WHP_PCI_DOS_WINDOW_PRESENT))
        return;
    printf("    %s MMIO window %08lX%08lX-%08lX%08lX; decode %s\n",
           kind,
           (unsigned long)(uint32_t)(base >> 32),
           (unsigned long)(uint32_t)base,
           (unsigned long)(uint32_t)(limit >> 32),
           (unsigned long)(uint32_t)limit,
           (flags & WHP_PCI_DOS_WINDOW_DECODE_ENABLED) ? "enabled" : "off");
    if ((flags & WHP_PCI_DOS_WINDOW_DECODE_ENABLED) &&
        (flags & WHP_PCI_DOS_WINDOW_TOUCHES_CONVENTIONAL))
        puts("    WARNING: decoded window overlaps BIOS conventional-address range.");
    else if (flags & WHP_PCI_DOS_WINDOW_TOUCHES_LOW_1M)
        puts("    NOTE: window includes some low 1-MiB physical addresses.");
    if (flags & WHP_PCI_DOS_WINDOW_SPANS_4G)
        puts("    NOTE: window straddles 4 GiB; DOS cannot map it directly.");
    if (flags & WHP_PCI_DOS_WINDOW_ABOVE_4G)
        puts("    NOTE: window begins above 4 GiB; DOS cannot map it directly.");
}

static void print_bar_memory(const uint8_t *cfg, size_t cfg_size,
                             unsigned int conventional_kb)
{
    unsigned int index, max_bars;
    unsigned int command = (unsigned int)cfg[4] |
                           ((unsigned int)cfg[5] << 8);
    max_bars = (cfg[0x0e] & 0x7fu) == 1u ? 2u : 6u;
    for (index = 0u; index < max_bars; ++index) {
        int status = whp_pci_dos_read_bar(cfg, cfg_size, index, &pci_bar);
        enum whp_pci_dos_bar_region region;
        if (status < 0) {
            printf("    BAR%u: invalid/unsupported descriptor; not mapped\n", index);
            continue;
        }
        if (status == 0)
            continue;
        region = whp_pci_dos_bar_region_of(&pci_bar, conventional_kb);
        printf("    BAR%u %s%s base=%08lX%08lX; decode %s\n",
               index, pci_bar.is_io ? "I/O" : "MMIO",
               pci_bar.is_64 ? " 64-bit" : "",
               (unsigned long)(uint32_t)(pci_bar.base >> 32),
               (unsigned long)(uint32_t)pci_bar.base,
               (command & (pci_bar.is_io ? 1u : 2u)) ? "enabled" : "off");
        switch (region) {
        case WHP_PCI_DOS_BAR_IO_OUTSIDE_16BIT:
            puts("    NOTE: I/O BAR base is outside x86 16-bit port space.");
            break;
        case WHP_PCI_DOS_BAR_CONVENTIONAL_BASE:
            if (command & 2u)
                puts("    WARNING: decoded MMIO BAR base is inside reported conventional RAM.");
            else
                puts("    NOTE: BAR base in conventional range, but PCI memory decode is off.");
            break;
        case WHP_PCI_DOS_BAR_LEGACY_BASE:
            puts("    NOTE: MMIO BAR base lies below 1 MiB (legacy physical region).");
            break;
        case WHP_PCI_DOS_BAR_PHYSICAL_MAPPING_REQUIRED:
            puts("    NOTE: MMIO base requires a verified physical-memory mapping.");
            break;
        case WHP_PCI_DOS_BAR_ABOVE_4G:
            puts("    NOTE: MMIO base above 4 GiB is not DOS directly mappable.");
            break;
        default:
            break; /* In-range I/O port address is not a safe-use claim. */
        }
        if (pci_bar.slots == 2u)
            ++index; /* Upper half belongs to this 64-bit BAR. */
    }
}

static void print_piix3_ide(const uint8_t *cfg, unsigned int length)
{
    unsigned int i;
    if (!whp_piix3_ide_decode(cfg, length, &piix3_info))
        return;
    printf("    PIIX3 IDE 8086:7010 PI=%02Xh class/header=%s\n",
           (unsigned int)piix3_info.prog_if,
           piix3_info.class_contract_ok ? "expected" : "unexpected");
    if (!piix3_info.class_contract_ok)
        return;
    printf("    PCI IOSE=%u BME=%u BMIBA=%08lXh (%s)\n",
           (unsigned int)piix3_info.io_enabled,
           (unsigned int)piix3_info.bus_master_enabled,
           (unsigned long)piix3_info.bmiba_raw,
           !piix3_info.bmiba_format_valid ? "invalid format" :
           (piix3_info.bmiba_assigned ? "assigned" : "unassigned"));
    for (i = 0u; i < 2u; ++i) {
        const struct whp_piix3_ide_channel *c = &piix3_info.channel[i];
        printf("    %s CMD=%04Xh CTL=%04Xh nominal IRQ=%u ",
               i ? "Secondary" : "Primary",
               (unsigned int)c->command_port, (unsigned int)c->control_port,
               (unsigned int)c->legacy_irq);
        if (c->timing_present)
            printf("IDETIM=%04Xh ", (unsigned int)c->idetim);
        else
            printf("IDETIM unread ");
        printf("expected decode=%s\n", whp_piix3_decode_name(c->expected_decode));
    }
    puts("    Register-derived expectation only; actual IRQ/ATA/DMA untested.");
}

/* Named fields come only from a BIOS-read PCI configuration snapshot.
 * Never touch a BAR address, read device MMIO or infer active driver support.
 */
static int print_pci_registers(const uint8_t *cfg, unsigned int length)
{
    struct whp_pci_config_report r;
    unsigned int index;
    if (!whp_pci_config_report_decode(cfg, length, &r)) {
        puts("    PCI configuration register report unavailable.");
        return 1;
    }
    printf("    PCI registers 00h Vendor=%04Xh Device=%04Xh\n",
           (unsigned int)r.vendor, (unsigned int)r.device);
    printf("    PCI 04h Command=%04Xh Status=%04Xh; "
           "08h Revision=%02Xh PI=%02Xh Subclass=%02Xh Class=%02Xh\n",
           (unsigned int)r.command, (unsigned int)r.status,
           (unsigned int)r.revision, (unsigned int)r.prog_if,
           (unsigned int)r.subclass, (unsigned int)r.class_code);
    printf("    PCI 0Ch CacheLine=%02Xh Latency=%02Xh Header=%02Xh BIST=%02Xh; "
           "3Ch IRQ-line=%02Xh IRQ-pin=%02Xh\n",
           (unsigned int)r.cache_line_size, (unsigned int)r.latency_timer,
           (unsigned int)r.header_type, (unsigned int)r.bist,
           (unsigned int)r.irq_line, (unsigned int)r.irq_pin);
    if (r.bar_count && !menu_room(r.bar_count, 2u * r.bar_count, "PCI base addresses"))
        return 0;
    for (index = 0u; index < r.bar_count; ++index)
        printf("    PCI %02Xh BAR%u raw=%08lXh (size not probed)\n",
               0x10u + index * 4u, index, (unsigned long)r.bars[index]);
    if (!menu_room(6u, 10u, "PCI layout and capabilities"))
        return 0;
    if (r.layout == 0u)
        printf("    PCI 2Ch SubsystemVendor=%04Xh SubsystemDevice=%04Xh\n",
               (unsigned int)r.subsystem_vendor,
               (unsigned int)r.subsystem_device);
    else if (r.layout == 1u)
        printf("    PCI 18h Primary=%u Secondary=%u Subordinate=%u "
               "SecondaryLatency=%u; 3Eh BridgeControl=%04Xh\n",
               (unsigned int)r.primary, (unsigned int)r.secondary,
               (unsigned int)r.subordinate,
               (unsigned int)r.secondary_latency,
               (unsigned int)r.bridge_control);
    switch (r.caps_status) {
    case WHP_PCI_CAP_HEADER_ONLY:
        printf("    PCI 34h CapPointer=%02Xh (header only; capabilities unread)\n",
               (unsigned int)r.caps_pointer);
        break;
    case WHP_PCI_CAP_COMPLETE:
        printf("    PCI 34h CapPointer=%02Xh (complete standard list)\n",
               (unsigned int)r.caps_pointer);
        if (r.pcie_cap_offset != 0u) {
            printf("    PCIe capability at %02Xh flags=%04Xh\n",
                   (unsigned int)r.pcie_cap_offset,
                   (unsigned int)r.pcie_flags);
            if (r.pcie_link_status_valid)
                printf("    PCIe %02Xh LinkStatus=%04Xh "
                       "speed-code=%u width=x%u DLL-active=%s "
                       "(snapshot only)\n",
                       (unsigned int)(r.pcie_cap_offset + 0x12u),
                       (unsigned int)r.pcie_link_status,
                       (unsigned int)(r.pcie_link_status & 0x0fu),
                       (unsigned int)((r.pcie_link_status >> 4) & 0x3fu),
                       !r.pcie_dll_active_valid ? "unreported" :
                       (r.pcie_link_status & 0x2000u) ? "1" : "0");
        }
        break;
    case WHP_PCI_CAP_MALFORMED:
        puts("    PCI 34h capability chain malformed; no PCIe inference.");
        break;
    default:
        puts("    PCI status does not advertise standard capabilities.");
        break;
    }
    return 1;
}

/* Firmware memory/resource survey: no RAM patterns or memory allocation.
 * Reads BIOS and BDA metadata, then checks XMS and EMS independently.
 * The BAR comparison reuses the existing read-only PCI BIOS transport.
 */
static int report_memory_resources(int for_menu)
{
    struct whp_memory_firmware firmware;
    struct whp_memory_survey summary;
    union REGS inregs, outregs;
    const volatile unsigned short __far *bda_word;
    struct whp_pci95_bios_reader reader;
    enum whp_pci95_bios_result result;
    unsigned int last_bus, version, bus, dev, fn, multifunction, devfn;
    unsigned int count = 0u, observations = 0u, errors = 0u, printed = 0u;
    unsigned int limit = for_menu ? 3u : 24u;
    unsigned int index, max_bars;
    enum whp_memory_bar_notice notice;
    const char *interpretation;

    memset(&firmware, 0, sizeof(firmware));
    memset(&inregs, 0, sizeof(inregs));
    memset(&outregs, 0, sizeof(outregs));
    int86(0x12, &inregs, &outregs);
    firmware.int12_kb = (uint16_t)outregs.w.ax;

    /* 0040:0013 is an ODD byte offset: never index a word array with 13/2. */
    bda_word = (const volatile unsigned short __far *)MK_FP(0x0040u, 0x0013u);
    firmware.bda_kb = (uint16_t)*bda_word;
    bda_word = (const volatile unsigned short __far *)MK_FP(0x0040u, 0x000eu);
    firmware.ebda_segment = (uint16_t)*bda_word;

    memset(&inregs, 0, sizeof(inregs));
    memset(&outregs, 0, sizeof(outregs));
    inregs.h.ah = 0x88u;
    int86(0x15, &inregs, &outregs);
    if (!outregs.w.cflag) {
        /* AH is part of the returned 16-bit KiB value, NOT a status byte. */
        firmware.int15_88_valid = 1u;
        firmware.int15_88_kb = (uint16_t)outregs.w.ax;
    }

    if (!whp_memory_survey_decode(&firmware, &summary))
        return 2;
    puts("Memory survey (BIOS, XMS, EMS, DPMI and PCI, no RAM test)");
    if (summary.conventional_valid)
        printf("  INT 12h conventional boundary: %u KiB (%05lXh)\n",
               (unsigned int)firmware.int12_kb,
               (unsigned long)summary.conventional_end);
    else
        printf("  INT 12h boundary: %u KiB (untrusted PC range)\n",
               (unsigned int)firmware.int12_kb);
    if (summary.bda_valid)
        printf("  BDA 0040:0013h: %u KiB%s\n",
               (unsigned int)firmware.bda_kb,
               summary.bda_mismatch ? " [DISAGREES WITH INT 12h]" : "");
    else
        puts("  BDA conventional-memory size unavailable/implausible.");
    if (summary.ebda_candidate)
        printf("  EBDA location candidate: %05lXh%s\n",
               (unsigned long)summary.ebda_base,
               summary.ebda_below_conventional_end ?
               " [DISAGREES WITH CONVENTIONAL BOUND]" : "");
    else
        puts("  EBDA unknown; 0040:000Eh can instead mean LPT4.");
    if (summary.legacy_extended_valid)
        printf("  INT 15h/88h legacy extended-memory estimate: %u KiB\n",
               (unsigned int)summary.legacy_extended_kb);
    else
        puts("  INT 15h/88h extended-memory estimate unavailable.");
    if (!menu_room(5u, 10u, "BIOS E820 memory map"))
        return -1;
    whp_e820_report(stdout);
    if (!menu_room(2u, 4u, "BIOS A20"))
        return -1;
    whp_a20_report(stdout);
    if (!menu_room(5u, 11u, "XMS and EMS"))
        return -1;
    whp_xms_report(stdout);
    {
        unsigned int ems_ready = whp_ems_report(stdout);
        if (!menu_room(4u, 8u, "Memory manager identity"))
            return -1;
        whp_memmgr_report(stdout, ems_ready);
    }
    if (!menu_room(5u, 10u, "DPMI host"))
        return -1;
    whp_dpmi_report(stdout);
    if (!for_menu) {
        puts("  A0000h-BFFFFh: legacy video; C0000h-FFFFFh: ROM/UMB.");
        puts("  These are NOT verified physical-RAM allocations.");
    }

    if (for_menu && !menu_room(7u, 17u, "PCI memory check"))
        return -1;
    if (!summary.conventional_valid) {
        puts("  PCI overlap scan unavailable: conventional bound untrusted.");
        return 0;
    }
    puts("  PCI memory BAR base check (sizes unknown, read only):");
    if (!pci_bios_installed(&last_bus, &version)) {
        puts("  No usable PCI BIOS; memory/PCI comparison unavailable.");
        return 0;
    }
    reader.read_word = bios_word;
    reader.context = 0;
    for (bus = 0u; bus <= last_bus; ++bus) {
        for (dev = 0u; dev < 32u; ++dev) {
            multifunction = 0u;
            for (fn = 0u; fn < 8u; ++fn) {
                if (fn != 0u && !multifunction)
                    break;
                devfn = (dev << 3) | fn;
                result = whp_pci95_bios_read_config(&reader, (uint8_t)bus,
                           (uint8_t)devfn, config_bytes, 64u);
                if (result == WHP_PCI95_BIOS_NO_DEVICE) {
                    if (fn == 0u)
                        break;
                    continue;
                }
                if (result != WHP_PCI95_BIOS_OK) {
                    ++errors;
                    if (fn == 0u)
                        break;
                    continue;
                }
                if (fn == 0u)
                    multifunction = (config_bytes[0x0eu] & 0x80u) != 0u;
                ++count;
                /* Disabled memory decode and I/O BARs are not active
                 * MMIO mappings. The BAR parser never performs sizing writes.
                 */
                if (!(config_bytes[4] & 0x02u))
                    continue;
                max_bars = (config_bytes[0x0eu] & 0x7fu) == 0u ? 6u :
                           (config_bytes[0x0eu] & 0x7fu) == 1u ? 2u : 0u;
                for (index = 0u; index < max_bars; ++index) {
                    int bar_status = whp_pci_dos_read_bar(
                        config_bytes, 64u, index, &pci_bar);
                    if (bar_status != 1)
                        continue;
                    notice = whp_memory_bar_check(&summary,
                               pci_bar.base, pci_bar.is_io, 1);
                    if (pci_bar.slots == 2u)
                        ++index;
                    if (notice == WHP_MEM_BAR_NONE)
                        continue;
                    ++observations;
                    if (printed >= limit)
                        continue;
                    switch (notice) {
                    case WHP_MEM_BAR_CONVENTIONAL:
                        interpretation = "POTENTIAL conventional RAM conflict";
                        break;
                    case WHP_MEM_BAR_EBDA_CANDIDATE:
                        interpretation = "possible EBDA-area base";
                        break;
                    case WHP_MEM_BAR_LOW_GAP:
                        interpretation = "low memory gap, allocation unknown";
                        break;
                    default:
                        interpretation = "legacy VGA/ROM/UMB (may be normal)";
                        break;
                    }
                    printf("  PCI %u:%02u.%u BAR%u=%08lX%08lXh: %s\n",
                           bus, dev, fn, (unsigned int)pci_bar.index,
                           (unsigned long)(uint32_t)(pci_bar.base >> 32),
                           (unsigned long)(uint32_t)pci_bar.base,
                           interpretation);
                    ++printed;
                }
            }
        }
    }
    printf("  PCI functions=%u, observations=%u, read errors=%u\n",
           count, observations, errors);
    if (observations > printed)
        printf("  %u observations omitted (use /M for more).\n",
               observations - printed);
    if (for_menu)
        puts("  Use /M for details. E820 map; no RAM test.");
    else {
        puts("  No BAR sizes, DMA buffers, RAM health or");
        puts("  installed-driver ownership verified; hints are not proof.");
    }
    return errors ? 1 : 0;
}

static int run_report(int show_all_pci, int hda_only)
{
    struct whp_pci95_bios_reader reader;
    enum whp_pci95_bios_result result;
    unsigned int last_bus, version, bus, dev, fn, multifn;
    unsigned int found_bridges = 0, found_nics = 0, found_hda = 0, found_storage = 0, found_usb = 0, found_isa_bridges = 0, found_serial = 0, read_errors = 0;
    unsigned int snapshot_size, devfn;
    unsigned int id_vendor, id_device, cls, subclass;
    int wanted_bridge, wanted_nic, wanted_hda, wanted_storage, wanted_usb, wanted_isa_bridge, wanted_serial, wanted_piix3;
    unsigned int conventional_kb;

    if (!hda_only) {
        report_dos_version();
        probe_legacy_bios(0);
    }
    conventional_kb = hda_only ? 0u : bios_conventional_memory_kb();
    if (conventional_kb)
        printf("WHPPROBE: BIOS conventional-memory boundary=%u KiB (not free RAM)\n",
               conventional_kb);
    else if (!hda_only)
        puts("WHPPROBE: BIOS conventional-memory boundary unavailable.");
    if (!pci_bios_installed(&last_bus, &version)) {
        puts("WHPPROBE: no usable INT 1Ah PCI BIOS (B101h).");
        if (!hda_only)
            puts("Legacy BIOS inventory above is available.");
        puts("No PCI reads attempted.");
        puts("Missing PCI BIOS does not prove PCIe or ISA hardware is absent.");
        return 2;
    }
    printf("WHPPROBE: PCI BIOS version %02Xh, last reported bus %u\n",
           version, last_bus);
    puts("READ ONLY. PCI BIOS configuration bytes 00h-FFh only.");
    reader.read_word = bios_word;
    reader.context = 0;
    for (bus = 0; bus <= last_bus; ++bus) {
        for (dev = 0; dev < 32u; ++dev) {
            multifn = 0;
            for (fn = 0; fn < 8u; ++fn) {
                if (fn != 0u && !multifn)
                    break;
                devfn = (dev << 3) | fn;
                result = whp_pci95_bios_read_config(&reader, (uint8_t)bus,
                           (uint8_t)devfn, config_bytes, 64u);
                if (result == WHP_PCI95_BIOS_NO_DEVICE) {
                    if (fn == 0u) break;
                    continue;
                }
                if (result != WHP_PCI95_BIOS_OK) {
                    printf("    PCI BIOS read failure at %u:%u.%u\n",
                           bus, dev, fn);
                    ++read_errors;
                    if (fn == 0u) break;
                    continue;
                }
                if (fn == 0u)
                    multifn = (unsigned int)((config_bytes[0x0eu] & 0x80u) != 0u);
                id_vendor = (unsigned int)(config_bytes[0] |
                           ((unsigned int)config_bytes[1] << 8));
                id_device = (unsigned int)(config_bytes[2] |
                           ((unsigned int)config_bytes[3] << 8));
                cls = config_bytes[0x0bu];
                subclass = config_bytes[0x0au];
                wanted_bridge = cls == 0x06u && subclass == 0x04u &&
                          (config_bytes[0x0eu] & 0x7fu) == 1u;
                wanted_isa_bridge = whp_dos_legacy_pci_isa_bridge(
                    config_bytes, 64u);
                wanted_serial = whp_dos_pci_serial_candidate(
                    config_bytes, 64u);
                wanted_nic = id_vendor == 0x10ecu && id_device == 0x8168u &&
                          cls == 0x02u && subclass == 0u;
                /* HDA is PCI class 04:03 / PI=00; this identifies only
                 * a controller candidate, never a codec or DMA interface.
                 */
                wanted_hda = whp_hda_is_candidate(config_bytes, 64u);
                if (hda_only) {
                    if (wanted_hda) {
                        printf("%u:%02u.%u HDA %04X:%04X\n",
                               bus, dev, fn, id_vendor, id_device);
                        whp_hda_pci_report(stdout, config_bytes, 64u);
                        ++found_hda;
                    }
                    continue;
                }
                /* PCI mass-storage: IDE, RAID or SATA controller class.
                 * This does not prove that any RAID volume exists.
                 */
                wanted_piix3 = id_vendor == 0x8086u && id_device == 0x7010u;
                wanted_storage = cls == 0x01u &&
                      (subclass == 0x01u || subclass == 0x04u ||
                       subclass == 0x06u);
                /* 0C:03 is USB; PI identifies UHCI/OHCI/EHCI/xHCI.
                 * FEh is a USB device, not a host controller.
                 */
                wanted_usb = cls == 0x0cu && subclass == 0x03u &&
                             config_bytes[9] != 0xfeu &&
                             (config_bytes[0x0eu] & 0x7fu) == 0u;
                if (!wanted_bridge && !wanted_nic && !wanted_hda &&
                    !wanted_storage && !wanted_usb && !wanted_isa_bridge &&
                    !wanted_serial && !wanted_piix3) {
                    if (show_all_pci) {
                        printf("%u:%02u.%u PCI %04X:%04X class=%02X:%02X:%02X\n",
                               bus, dev, fn, id_vendor, id_device,
                               cls, subclass, (unsigned int)config_bytes[9]);
                        print_pci_registers(config_bytes, 64u);
                    } else if (cls == 0x06u && subclass == 0u) {
                        printf("%u:%02u.%u host bridge %04X:%04X (not PCI type-1)\n",
                               bus, dev, fn, id_vendor, id_device);
                    }
                    continue;
                }
                /* A full 256-byte snapshot is optional for capabilities.
                 * Failure does not invalidate the already-read 64-byte header.
                 */
                snapshot_size = 64u;
                if (whp_pci95_bios_read_config(&reader, (uint8_t)bus,
                         (uint8_t)devfn, config_bytes, 256u) == WHP_PCI95_BIOS_OK)
                    snapshot_size = 256u;
                else {
                    result = whp_pci95_bios_read_config(&reader, (uint8_t)bus,
                                   (uint8_t)devfn, config_bytes, 64u);
                    if (result != WHP_PCI95_BIOS_OK) {
                        ++read_errors;
                        continue; /* Device was not stable during read. */
                    }
                }
                if (wanted_serial) {
                    ++found_serial;
                    printf("%u:%02u.%u PCI serial/multiport %04X:%04X"
                           " class=07:%02X:%02X\n",
                           bus, dev, fn, id_vendor, id_device,
                           (unsigned int)config_bytes[10],
                           (unsigned int)config_bytes[9]);
                    puts("    Controller candidate; COM numbers and UART unverified.");
                }
                if (wanted_isa_bridge) {
                    ++found_isa_bridges;
                    printf("%u:%02u.%u ISA/LPC bridge class 06:01 %04X:%04X\n",
                           bus, dev, fn, id_vendor, id_device);
                    puts("    PCI class only; legacy bus and physical ISA slots unverified.");
                }
                if (wanted_usb &&
                    whp_usb_pci_hci_decode(config_bytes, snapshot_size,
                                           &usb_info)) {
                    ++found_usb;
                    printf("%u:%02u.%u USB %04X:%04X class=0C:03:%02X HCI=%s\n",
                           bus, dev, fn,
                           (unsigned int)usb_info.vendor,
                           (unsigned int)usb_info.device,
                           (unsigned int)usb_info.prog_if,
                           whp_usb_hci_name(usb_info.hci));
                    printf("    PCI-rev=%02Xh subsystem=%04X:%04X command=%04Xh IRQ=%u/%u\n",
                           (unsigned int)usb_info.revision,
                           (unsigned int)usb_info.subsystem_vendor,
                           (unsigned int)usb_info.subsystem_device,
                           (unsigned int)usb_info.command,
                           (unsigned int)usb_info.irq_line,
                           (unsigned int)usb_info.irq_pin);
                    printf("    %s\n", whp_usb_hci_speed_context(usb_info.hci));
                    if (usb_info.amd_family_id_hint != WHP_USB_HCI_UNKNOWN)
                        printf("    AMD FCH family ID hints %s%s\n",
                               whp_usb_hci_name(usb_info.amd_family_id_hint),
                               usb_info.id_pi_conflict ?
                               "; PCI PI disagrees: investigate" : "");
                    puts("    Physical ports, devices, routing and active speeds NOT verified.");
                }
                if (wanted_piix3)
                    print_piix3_ide(config_bytes, snapshot_size);
                if (wanted_storage &&
                    whp_storage_decode_pci(config_bytes, snapshot_size,
                                           &storage_info)) {
                    ++found_storage;
                    printf("%u:%02u.%u STORAGE %04X:%04X class=01:%02X:%02X mode=%s\n",
                           bus, dev, fn,
                           (unsigned int)storage_info.vendor,
                           (unsigned int)storage_info.device,
                           (unsigned int)storage_info.subclass,
                           (unsigned int)storage_info.prog_if,
                           whp_storage_mode_name(storage_info.pci_mode));
                    printf("    PCI-rev=%02Xh subsystem=%04X:%04X command=%04Xh IRQ=%u/%u\n",
                           (unsigned int)storage_info.revision,
                           (unsigned int)storage_info.subsystem_vendor,
                           (unsigned int)storage_info.subsystem_device,
                           (unsigned int)storage_info.command,
                           (unsigned int)storage_info.irq_line,
                           (unsigned int)storage_info.irq_pin);
                    if (storage_info.amd_fch_id_hint != WHP_STORAGE_MODE_UNKNOWN) {
                        printf("    AMD FCH SATA ID hints %s%s\n",
                               whp_storage_mode_name(storage_info.amd_fch_id_hint),
                               storage_info.mode_disagrees ?
                               "; PCI class/PI differs: investigate" : "");
                    }
                    puts("    Firmware selection and RAID array state NOT verified.");
                }
                if (wanted_bridge &&
                    whp_pci95_decode_bridge(config_bytes, snapshot_size,
                                            &bridge_info) == WHP_PCI95_PARSE_OK) {
                    ++found_bridges;
                    printf("%u:%02u.%u BRIDGE %04X:%04X primary=%u child=%u last=%u\n",
                           bus, dev, fn, id_vendor, id_device,
                           (unsigned int)bridge_info.primary,
                           (unsigned int)bridge_info.secondary,
                           (unsigned int)bridge_info.subordinate);
                    printf("    PCI command %04Xh; memory window %s\n",
                           (unsigned int)bridge_info.command,
                           bridge_info.mem_window_present ? "declared" :
                                                            "disabled/invalid");
                    print_caps("bridge", (int)bridge_info.caps,
                               (unsigned int)bridge_info.pcie_cap_offset);
                    if (bridge_info.mem_window_present)
                        print_memory_window("nonprefetchable",
                                           (uint64_t)bridge_info.mem_base,
                                           (uint64_t)bridge_info.mem_limit,
                                           conventional_kb,
                                           (bridge_info.command & 2u) != 0u);
                    if (bridge_info.pref_window_present)
                        print_memory_window("prefetchable",
                                           bridge_info.pref_base,
                                           bridge_info.pref_limit,
                                           conventional_kb,
                                           (bridge_info.command & 2u) != 0u);
                    /* AMD BKDG Family 12h section 2.11: port location is
                     * an identity clue, not proof of a populated link.
                     * Never change indexed NB/PCIe configuration registers.
                     */
                    if (whp_amd12_pcie_decode(config_bytes, snapshot_size,
                              bus, dev, fn, bridge_info.pcie_cap_offset,
                              &root_info)) {
                        printf("    %s: %s (documented topology candidate)\n",
                               whp_amd12_pcie_origin_name(root_info.origin),
                               whp_amd12_pcie_port_name(root_info.port));
                        if (root_info.pcie_link_status_valid)
                            printf("    PCIe negotiated speed-code=%u width=x%u DLL-active=%s\n",
                                   (unsigned int)root_info.negotiated_speed_code,
                                   (unsigned int)root_info.negotiated_width,
                                   !root_info.link_active_valid ? "unreported" :
                                   root_info.link_active ? "1" : "0");
                        else
                            puts("    PCIe Link Status not in validated snapshot.");
                        puts("    Link training, physical wiring and driver binding NOT verified.");
                    }
                }
                if (wanted_hda &&
                    (!whp_hda_is_candidate(config_bytes, snapshot_size) ||
                     id_vendor != (unsigned int)(config_bytes[0] |
                                 ((unsigned int)config_bytes[1] << 8)) ||
                     id_device != (unsigned int)(config_bytes[2] |
                                 ((unsigned int)config_bytes[3] << 8)))) {
                    puts("    HDA PCI identity changed during read; skipped.");
                    ++read_errors;
                    continue;
                }
                if (wanted_hda) {
                    ++found_hda;
                    printf("%u:%02u.%u HDA controller candidate %04X:%04X\n",
                           bus, dev, fn, id_vendor, id_device);
                    whp_hda_pci_report(stdout, config_bytes, snapshot_size);
                }
                if (wanted_nic &&
                    whp_rtl8111e_decode_pci_snapshot(config_bytes,
                              snapshot_size, &nic_info) == WHP_PCI_SNAPSHOT_OK) {
                    ++found_nics;
                    printf("%u:%02u.%u REALTEK FAMILY %04X:%04X PCI-rev=%02Xh\n",
                           bus, dev, fn, id_vendor, id_device,
                           (unsigned int)nic_info.pci_revision);
                    printf("    subsystem=%04X:%04X command=%04Xh IRQ-line=%u\n",
                           (unsigned int)nic_info.subsystem_vendor,
                           (unsigned int)nic_info.subsystem_device,
                           (unsigned int)nic_info.command,
                           (unsigned int)nic_info.irq_line);
                    print_caps("endpoint", (int)nic_info.capabilities,
                               (unsigned int)nic_info.pcie_cap_offset);
                    puts("    NOTE: PCI revision is NOT RTL8111E MAC TxConfig/XID.");
                }
                /* Inspect assigned BAR bases from the already-read PCI
                 * header. Sizes and ownership are unknown: no sizing writes,
                 * BIOS reconfiguration, physical dereferences, or DMA.
                 */
                print_bar_memory(config_bytes, snapshot_size, conventional_kb);
                print_pci_registers(config_bytes, snapshot_size);
            }
        }
    }
    if (hda_only) {
        printf("WHPPROBE: %u HDA candidate(s), %u read error(s).\n",
               found_hda, read_errors);
        puts("Only PCI BIOS-visible functions checked; codec state unknown.");
        return read_errors ? 1 : 0;
    }
    printf("WHPPROBE: PCI %u bridge(s), %u ISA/LPC bridge candidate(s), %u RTL8168/8111 candidate(s), %u HDA candidate(s), %u storage controller(s), %u USB HCI(s), %u read error(s).\n",
           found_bridges, found_isa_bridges, found_nics, found_hda, found_storage, found_usb, read_errors);
    printf("WHPPROBE: %u PCI serial/multiport candidate(s).\n", found_serial);
    puts("A DOS PCI BIOS result is not Windows 95 PCI.VXD/NDIS validation.");
    return read_errors ? 1 : 0;
}

/* Only interactive screen presentation touches video BIOS. Redirection,
 * report printing and the original PCI read-only transport stay unchanged.
 */
static void menu_clear(void)
{
    fflush(stdout);
    if (!whp_menu_clear_text(&menu_screen))
        puts("\n----------------------------------");
}

static int menu_read_key(void)
{
    int key;
    fflush(stdout);
    key = getch();
    if (key == 0 || key == 0xe0)
        return 0x100 | getch();
    return key;
}

static void menu_header(const char *title)
{
    if (menu_screen.columns == 40u) {
        puts(title);
        return;
    }
    puts("WHP Diagnostics - DOS System Probe");
    puts("==================================");
    puts(title);
    puts("----------------------------------");
}

/* Check the real cursor after DOS has wrapped the previous block. The
 * largest possible next block is measured in 80- and 40-column rows.
 * Batch callers never open a menu screen and never wait for input. */
static int menu_room(unsigned int wide, unsigned int narrow, const char *title)
{
    int key;
    if (!menu_screen.rows)
        return 1;
    fflush(stdout);
    if (whp_menu_fits(&menu_screen, menu_screen.columns < 80u ? narrow : wide))
        return 1;
    puts("[Enter/Space] More  [Esc/Q] Menu");
    do {
        key = menu_read_key();
        if (whp_probe_menu_back(key))
            return 0;
    } while (key != 13 && key != ' ');
    menu_clear();
    menu_header(title);
    return 1;
}

static void menu_pause(void)
{
    puts("[Enter/Esc/Q] Return to menu");
    for (;;) {
        int key = menu_read_key();
        if (key == 13 || whp_probe_menu_back(key))
            return;
    }
}

/* Display only one matching PCI function, and defer its 256-byte
 * configuration read until requested. Never dereference BAR addresses.
 */
static int menu_device(const struct whp_pci95_bios_reader *reader,
                       unsigned int bus, unsigned int dev,
                       unsigned int fn, unsigned int index)
{
    unsigned int vendor, device, snapshot_size;
    enum whp_pci95_bios_result result;
    int key;
    vendor = (unsigned int)config_bytes[0] |
             ((unsigned int)config_bytes[1] << 8);
    device = (unsigned int)config_bytes[2] |
             ((unsigned int)config_bytes[3] << 8);
    menu_clear();
    menu_header("PCI function summary");
    printf("Device %u: bus %u, device %u, function %u\n",
           index, bus, dev, fn);
    printf("PCI ID %04X:%04X    Revision %02Xh\n",
           vendor, device, (unsigned int)config_bytes[8]);
    printf("Class %02X:%02X:%02X    Header %02Xh\n",
           (unsigned int)config_bytes[11], (unsigned int)config_bytes[10],
           (unsigned int)config_bytes[9], (unsigned int)config_bytes[14]);
    if (whp_hda_is_candidate(config_bytes, 64u))
        whp_hda_pci_report(stdout, config_bytes, 64u);
    else
        puts("A PCI identity does not establish a working driver.");
    puts("\n[R] Regs  [Enter/N] Next  [Esc/Q] Menu");
    for (;;) {
        key = menu_read_key();
        if (whp_probe_menu_back(key))
            return 0;
        if (key == 13 || key == 'n' || key == 'N')
            return 1;
        if (key == 'r' || key == 'R')
            break;
    }

    /* The transport preserves the original 64-byte header on failure. */
    snapshot_size = 64u;
    result = whp_pci95_bios_read_config(reader, (uint8_t)bus,
                 (uint8_t)((dev << 3) | fn), config_bytes, 256u);
    if (result == WHP_PCI95_BIOS_OK)
        snapshot_size = 256u;
    menu_clear();
    menu_header("Standard PCI configuration registers");
    printf("%u:%02u.%u  ID %04X:%04X\n", bus, dev, fn, vendor, device);
    if (snapshot_size == 64u)
        puts("Extended snapshot unavailable: header registers only.");
    if (!print_pci_registers(config_bytes, snapshot_size))
        return 0;
    puts("[Enter/N] Next device  [Esc/Q] Menu");
    for (;;) {
        key = menu_read_key();
        if (whp_probe_menu_back(key))
            return 0;
        if (key == 13 || key == 'n' || key == 'N')
            return 1;
    }
}

static void menu_pci(unsigned int section)
{
    struct whp_pci95_bios_reader reader;
    enum whp_pci95_bios_result result;
    unsigned int last_bus, version, bus, dev, fn, multifn, devfn;
    unsigned int matches = 0u, errors = 0u;
    menu_clear();
    menu_header(whp_probe_menu_label(section));
    puts("Reading PCI BIOS configuration headers...");
    fflush(stdout);
    if (!pci_bios_installed(&last_bus, &version)) {
        puts("No usable PCI BIOS service. Hardware presence is unknown.");
        menu_pause();
        return;
    }
    reader.read_word = bios_word;
    reader.context = 0;
    for (bus = 0u; bus <= last_bus; ++bus) {
        for (dev = 0u; dev < 32u; ++dev) {
            multifn = 0u;
            for (fn = 0u; fn < 8u; ++fn) {
                if (fn && !multifn)
                    break;
                devfn = (dev << 3) | fn;
                result = whp_pci95_bios_read_config(&reader, (uint8_t)bus,
                                (uint8_t)devfn, config_bytes, 64u);
                if (result == WHP_PCI95_BIOS_NO_DEVICE) {
                    if (!fn)
                        break;
                    continue;
                }
                if (result != WHP_PCI95_BIOS_OK) {
                    ++errors;
                    if (!fn)
                        break;
                    continue;
                }
                if (!fn)
                    multifn = (config_bytes[14] & 0x80u) != 0u;
                if (!whp_probe_menu_matches(section, config_bytes, 64u))
                    continue;
                ++matches;
                if (!menu_device(&reader, bus, dev, fn, matches))
                    return;
            }
        }
    }
    menu_clear();
    menu_header(whp_probe_menu_label(section));
    printf("Completed: %u match(es), %u read error(s).\n", matches, errors);
    puts("Neither PCI configuration nor device state was modified.");
    menu_pause();
}

static int menu_main(void)
{
    unsigned int selected = 1u, i;
    enum whp_probe_menu_action action;
    for (;;) {
        menu_clear();
        menu_header(menu_screen.columns == 40u ? "WHPPROBE - Main menu" : "Main menu");
        for (i = 1u; i <= 9u; ++i)
            printf(" %c %u. %s\n", i == selected ? '>' : ' ',
                   i, whp_probe_menu_label(i));
        puts("\n[Up/Down] Select  [Enter/1-9] Open");
        puts("[Esc/Q/0] Exit  WHPPROBE /? for help");
        puts("Read-only. No driver installation.");
        action = whp_probe_menu_key(&selected, menu_read_key());
        if (action == WHP_MENU_EXIT) {
            menu_clear();
            return 0;
        }
        if (action != WHP_MENU_OPEN)
            continue;
        if (selected == 1u) {
            unsigned int kb;
            menu_clear();
            menu_header(whp_probe_menu_label(selected));
            report_dos_version();
            kb = bios_conventional_memory_kb();
            if (kb)
                printf("Conventional memory boundary: %u KiB\n", kb);
            else
                puts("Conventional memory boundary unavailable.");
            puts("Boundary does not measure free RAM.");
            puts("\n[M] Memory/PCI  [C] ACPI");
            puts("CONFIG.SYS  [T] Stacks  [B] Buffers");
            puts("            [L] Last drive [H] HIMEM");
            puts("WHPPROBE /V (VESA) or /D (ports)");
            puts("[Enter/Esc/Q] Menu");
            for (;;) {
                int key = menu_read_key();
                if (key == 13 || whp_probe_menu_back(key))
                    break;
                if (key == 't' || key == 'T' || key == 'b' || key == 'B' ||
                    key == 'l' || key == 'L' || key == 'h' || key == 'H') {
                    enum whp_config_key topic = WHP_CONFIG_STACKS;
                    if (key == 'b' || key == 'B')
                        topic = WHP_CONFIG_BUFFERS;
                    if (key == 'l' || key == 'L')
                        topic = WHP_CONFIG_LASTDRIVE;
                    if (key == 'h' || key == 'H')
                        topic = WHP_CONFIG_HIMEM;
                    menu_clear();
                    menu_header(whp_config_name(topic));
                    report_config(NULL, topic);
                    menu_pause();
                    break;
                }
                if (key == 'c' || key == 'C') {
                    menu_clear();
                    menu_header("ACPI firmware observations");
                    if (report_acpi() >= 0)
                        menu_pause();
                    break;
                }
                if (key == 'm' || key == 'M') {
                    menu_clear();
                    menu_header("Memory and PCI resource observations");
                    if (report_memory_resources(1) >= 0)
                        menu_pause();
                    break;
                }
            }
        } else if (selected == 2u) {
            menu_clear();
            menu_header(whp_probe_menu_label(selected));
            if (!probe_legacy_bios(0))
                continue;
            puts("[S] COM status  [Enter/Esc/Q] Menu");
            for (;;) {
                int key = menu_read_key();
                if (key == 13 || whp_probe_menu_back(key))
                    break;
                if (key == 's' || key == 'S') {
                    menu_clear();
                    menu_header("Explicit COM BIOS status request");
                    if (probe_legacy_bios(1))
                        menu_pause();
                    break;
                }
            }
        } else {
            menu_pci(selected);
        }
    }
}

int main(int argc, char **argv)
{
    puts(whp_probe_scope_line(WHP_PROBE_SCOPE_DOS_BIOS_PCI));
    if ((argc == 2 || argc == 3) && (strcmp(argv[1], "/STACKS") == 0 ||
                                     strcmp(argv[1], "--stacks") == 0))
        return report_config(argc == 3 ? argv[2] : NULL, WHP_CONFIG_STACKS);
    if ((argc == 2 || argc == 3) && (strcmp(argv[1], "/BUFFERS") == 0 ||
                                     strcmp(argv[1], "--buffers") == 0))
        return report_config(argc == 3 ? argv[2] : NULL, WHP_CONFIG_BUFFERS);
    if ((argc == 2 || argc == 3) && (strcmp(argv[1], "/LASTDRIVE") == 0 ||
                                     strcmp(argv[1], "--lastdrive") == 0))
        return report_config(argc == 3 ? argv[2] : NULL, WHP_CONFIG_LASTDRIVE);
    if ((argc == 2 || argc == 3) && (strcmp(argv[1], "/HIMEM") == 0 ||
                                     strcmp(argv[1], "--himem") == 0))
        return report_config(argc == 3 ? argv[2] : NULL, WHP_CONFIG_HIMEM);
    if (argc >= 2 && (strcmp(argv[1], "/VCACHE") == 0 ||
                      strcmp(argv[1], "--vcache") == 0))
        return report_vcache(argc, argv);
    if (argc == 3 && (strcmp(argv[1], "/ATA") == 0 ||
                      strcmp(argv[1], "--ata") == 0))
        return report_ata(argv[2]);
    if (argc == 3 && (strcmp(argv[1], "/ATAFILE") == 0 ||
                      strcmp(argv[1], "--atafile") == 0))
        return report_ata_file(argv[2]);
    if (argc == 2 && (strcmp(argv[1], "/C") == 0 ||
                      strcmp(argv[1], "--acpi") == 0))
        return report_acpi();
    if (argc == 2 && (strcmp(argv[1], "/V") == 0 ||
                      strcmp(argv[1], "--vesa") == 0))
        return report_vesa();
    if (argc == 2 && (strcmp(argv[1], "/D") == 0 ||
                      strcmp(argv[1], "--ports") == 0))
        return report_video_ports();
    if (argc == 2 && (strcmp(argv[1], "/DPMI") == 0 ||
                      strcmp(argv[1], "--dpmi") == 0)) {
        whp_dpmi_report(stdout);
        return 0;
    }
    if (argc == 2 && (strcmp(argv[1], "/EMS") == 0 ||
                      strcmp(argv[1], "--ems") == 0)) {
        whp_memmgr_report(stdout, whp_ems_report(stdout));
        return 0;
    }
    if (argc == 2 && (strcmp(argv[1], "/XMS") == 0 ||
                      strcmp(argv[1], "--xms") == 0)) {
        whp_xms_report(stdout);
        return 0;
    }
    if (argc == 2 && (strcmp(argv[1], "/A20") == 0 ||
                      strcmp(argv[1], "--a20") == 0)) {
        whp_a20_report(stdout);
        return 0;
    }
    if (argc == 2 && (strcmp(argv[1], "/M") == 0 ||
                      strcmp(argv[1], "--memory") == 0))
        return report_memory_resources(0);
    if (argc == 2 && (strcmp(argv[1], "/HDA") == 0 ||
                      strcmp(argv[1], "--hda") == 0))
        return run_report(0, 1);
    if (argc == 3 && (strcmp(argv[1], "/HDAFILE") == 0 ||
                      strcmp(argv[1], "--hdafile") == 0)) {
        FILE *input = fopen(argv[2], "rb");
        int rc;
        if (!input || isatty(fileno(input))) {
            if (input) fclose(input);
            puts("Cannot read captured HDA register file.");
            return 1;
        }
        rc = whp_hda_regs_file(input, stdout);
        fclose(input);
        return rc;
    }
    if (argc == 2 && (strcmp(argv[1], "/R") == 0 ||
                      strcmp(argv[1], "--report") == 0))
        return run_report(0, 0);
    if (argc == 2 && (strcmp(argv[1], "/A") == 0 ||
                      strcmp(argv[1], "--all-pci") == 0))
        return run_report(1, 0);
    if (argc == 2 && (strcmp(argv[1], "/S") == 0 ||
                      strcmp(argv[1], "--serial") == 0)) {
        probe_legacy_bios(1);
        return 0;
    }
    if (argc == 2 && (strcmp(argv[1], "/?") == 0 ||
                      strcmp(argv[1], "--help") == 0)) {
        puts("WHPPROBE [/R|/A|/M|/A20|/XMS|/EMS|/DPMI|/S|/C|/D|/V|/?]");
        puts("WHPPROBE /STACKS [file] = review CONFIG.SYS interrupt stacks.");
        puts("WHPPROBE /BUFFERS [file] = review CONFIG.SYS disk buffers.");
        puts("WHPPROBE /LASTDRIVE [file] = review the requested drive letter limit.");
        puts("WHPPROBE /VCACHE file [Windows release] [RAM MiB] = review SYSTEM.INI.");
        puts("WHPPROBE /HIMEM [file] = review HIMEM /MACHINE.");
        puts("Omit [file] to check the boot drive's CONFIG.SYS.");
        puts("No option: DOS menu when interactive; report if redirected.");
        puts("/R = standard report; /A = all PCI; /M = memory survey.");
        puts("/ATA P0|P1|S0|S1 = explicit PIIX3 IDENTIFY (real mode only).");
        puts("/ATAFILE file = decode captured 512-byte IDENTIFY data.");
        puts("/HDA = PCI HD Audio controller inventory (no MMIO).");
        puts("/HDAFILE file = decode captured 96-byte HDA MMIO data.");
        puts("/A20 = BIOS gate state and control methods only (also in /M).");
        puts("/XMS = XMS manager, HMA, A20 and free blocks (also in /M).");
        puts("/DPMI = real-mode protected-mode host query; no switch (also /M).");
        puts("/EMS = EMS and memory manager identity evidence (also in /M).");
        puts("/S = explicit COM1-4 BIOS status; may consume UART flags.");
        puts("/C = read-only legacy ACPI firmware scan.");
        puts("/D = video ports (DVI, VGA) in the video BIOS; reads memory only.");
        puts("/V = VESA video BIOS report; sets no video mode.");
        return 0;
    }
    if (argc != 1) {
        puts("Invalid option. Run WHPPROBE /?");
        return 2;
    }
    /* Preserve WHPPROBE > PCI.TXT without screen clearing or key input. */
    if (!whp_menu_console())
        return run_report(0, 0);
    return menu_main();
}
