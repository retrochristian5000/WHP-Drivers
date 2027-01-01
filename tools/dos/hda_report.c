#include "hda_report.h"

int whp_hda_pci_report(FILE *out, const uint8_t *cfg, size_t len)
{
    struct whp_hda_pci p;
    enum whp_hda_pci_result result = whp_hda_decode_pci(cfg, len, &p);
    if (!out || (result != WHP_HDA_PCI_CLASS_CANDIDATE &&
                 result != WHP_HDA_PCI_AMD_FCH_CANDIDATE &&
                 result != WHP_HDA_PCI_INTEL_CANDIDATE))
        return 0;
    fprintf(out, "  %s (PCI ID hint)\n", whp_hda_family(&p));
    fprintf(out, "  Subsystem %04X:%04X, rev %02Xh\n",
            (unsigned int)p.subsystem_vendor, (unsigned int)p.subsystem_device,
            (unsigned int)p.pci_revision);
    fprintf(out, "  MMIO decode %s; bus master %s\n",
            p.command & 2u ? "on" : "off", p.command & 4u ? "on" : "off");
    if (p.bar_kind == WHP_HDA_BAR_MMIO32 || p.bar_kind == WHP_HDA_BAR_MMIO64) {
        fprintf(out, "  BAR0 %u-bit: %08lX%08lXh\n",
                p.bar_kind == WHP_HDA_BAR_MMIO64 ? 64u : 32u,
                (unsigned long)(uint32_t)(p.mmio_base >> 32),
                (unsigned long)(uint32_t)p.mmio_base);
        if (p.mmio_base >> 32)
            fputs("  Above 4 GiB; not DOS mapped.\n", out);
    } else {
        fputs(p.bar_kind == WHP_HDA_BAR_UNASSIGNED ? "  BAR0 unassigned.\n" :
              "  BAR0 not a valid MMIO assignment.\n", out);
    }
    if (p.irq_line == 0xffu || p.irq_pin == 0u || p.irq_pin > 4u)
        fputs("  Legacy IRQ routing unknown.\n", out);
    else
        fprintf(out, "  IRQ line %u pin %u (routing hint)\n",
                (unsigned int)p.irq_line, (unsigned int)p.irq_pin);
    fputs("  BAR size and mapping not verified.\n"
          "  Codec, DMA and playback not tested.\n", out);
    return 1;
}

int whp_hda_regs_file(FILE *input, FILE *out)
{
    uint8_t bytes[WHP_HDA_MMIO_BYTES];
    struct whp_hda_regs r;
    enum whp_hda_regs_result result;
    int extra;
    if (!input || !out)
        return 1;
    if (fread(bytes, 1, sizeof(bytes), input) != sizeof(bytes)) {
        fputs("Expected exactly 96 captured HDA MMIO bytes.\n", out);
        return 1;
    }
    extra = fgetc(input);
    if (extra != EOF || ferror(input)) {
        fputs("Expected exactly 96 captured HDA MMIO bytes.\n", out);
        return 1;
    }
    result = whp_hda_decode_regs(bytes, sizeof(bytes), &r);
    if (result != WHP_HDA_REGS_OK) {
        fprintf(out, "Unsupported or malformed HDA capture (status %u).\n",
                (unsigned int)result);
        return 1;
    }
    fprintf(out, "Captured HDA version %u.%u; GCAP=%04Xh\n",
            (unsigned int)r.major, (unsigned int)r.minor, (unsigned int)r.gcap);
    fprintf(out, "Streams: output=%u input=%u bidirectional=%u; SDO=%u\n",
            (unsigned int)r.output_streams, (unsigned int)r.input_streams,
            (unsigned int)r.bidir_streams, (unsigned int)r.serial_data_outputs);
    fprintf(out, "64-bit DMA capability: %s (not BAR width)\n",
            r.supports_64bit ? "yes" : "no");
    fprintf(out, "GCTL.CRST=%u; STATESTS=%04Xh (latched changes)\n",
            (unsigned int)(r.gctl & 1u), (unsigned int)r.statests);
    fprintf(out, "CORB/RIRB supported-size bits (2/16/256): %u/%u\n",
            (unsigned int)r.corb_supported_sizes, (unsigned int)r.rirb_supported_sizes);
    fputs("STATESTS is not a codec ID or current presence test.\n"
          "Capture provenance, mapping and playback unverified.\n", out);
    return 0;
}
