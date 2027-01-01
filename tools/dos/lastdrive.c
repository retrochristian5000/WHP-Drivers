#include "lastdrive.h"
#include "config_sys.h"

int whp_lastdrive_report(FILE *input, FILE *output, enum whp_dos_api_profile profile)
{
    struct whp_config_entry s;
    int letter;

    fputs("CONFIG.SYS file evidence only. The active drive limit is unknown.\n", output);
    if (whp_config_read(input, output, WHP_CONFIG_LASTDRIVE, &s))
        return 1;
    if (!s.found && !s.ambiguous)
        fputs("No explicit LASTDRIVE or LASTDRIVEHIGH found.\n", output);
    if (!whp_config_can_advise(&s, output, profile))
        return 0;
    if (!s.found) {
        fputs("Keep the DOS default if all required letters are available.\n"
              "For MSCDEX, SUBST or network drives, allow the highest letter needed.\n",
              output);
        return 0;
    }
    if (s.high && profile == WHP_DOS_PROFILE_622) {
        fputs("MS-DOS 6.22 uses LASTDRIVE. Verify LASTDRIVEHIGH against the boot DOS.\n",
              output);
        return 0;
    }
    if (s.malformed) {
        fputs("Use one letter from A through Z without a colon.\n", output);
        return 0;
    }

    letter = 'A' + (int)s.count - 1;
    fprintf(output, "Requested last letter: %c (%u letter slot%s starting at A).\n",
            letter, s.count, s.count == 1u ? "" : "s");
    if (s.high)
        fputs("Upper memory requested for drive data. Verify placement after boot.\n", output);
    fputs("Drives assigned during startup can raise the effective limit.\n", output);
    if (letter == 'Z') {
        fputs("Z already covers every letter. Check for drive conflicts if mapping fails.\n",
              output);
    } else {
        fprintf(output, "If MSCDEX, SUBST or a network drive needs %c, try %s=%c.\n",
                letter + 1, s.high ? "LASTDRIVEHIGH" : "LASTDRIVE", letter + 1);
        fputs("Keep the current setting if all needed letters are covered.\n", output);
    }
    return 0;
}
