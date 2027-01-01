/* Advisory CONFIG.SYS inspection only; never load a driver or toggle A20. */
#include "himem.h"
#include "config_sys.h"

int whp_himem_report(FILE *input, FILE *output, enum whp_dos_api_profile profile)
{
    static const char *const references[] = {
        "IBM PC/AT", "IBM PS/2", "Phoenix Cascade", "HP Vectra A/A+",
        "AT&T 6300 Plus", "Acer 1100", "Toshiba 1600/1200XE/5100",
        "Wyse 12.5MHz 286", "Tulip SX", "Zenith ZBIOS", "IBM PC/AT AT1",
        "IBM PC/AT AT2 or CSS Labs", "IBM PC/AT AT3 or Philips",
        "HP Vectra FASTHP", "IBM 7552", "Bull Micral 60", "Dell XBIOS"
    };
    struct whp_config_entry scan;
    fputs("HIMEM.SYS file evidence, not live handler.\n", output);
    if (whp_config_read(input, output, WHP_CONFIG_HIMEM, &scan))
        return 1;
    if (!scan.found)
        fputs("No explicit HIMEM.SYS line recognized.\n", output);
    if (!whp_config_can_advise(&scan, output, profile))
        return 0;
    if (!scan.found)
        return 0;
    if (scan.malformed || scan.high) {
        fputs("Review syntax/placement and driver version.\n"
              "No handler recommendation.\n", output);
        return 0;
    }
    if (scan.has_second) {
        fprintf(output, "Requested handler: %u (not confirmed active).\n", scan.count);
        if (scan.count >= 1u && scan.count <= sizeof(references) / sizeof(references[0]))
            fprintf(output, "Historical type: %s.\n", references[scan.count - 1u]);
    } else
        fputs("Automatic handler selection requested.\n", output);
    fputs("Keep a working configuration.\n"
          "If A20 fails, check /A20 and /XMS.\n"
          "Back up; prepare a recovery boot disk.\n"
          "For confirmed AT: /M:1; PS/2: /M:2.\n"
          "Verify exact machine and HIMEM version.\n"
          "Never infer a handler from CPU or ports.\n"
          "Wrong handlers can hang boot.\n", output);
    return 0;
}
