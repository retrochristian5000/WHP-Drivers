#include "buffers.h"
#include "config_sys.h"

int whp_buffers_report(FILE *input, FILE *output, enum whp_dos_api_profile profile)
{
    struct whp_config_entry s;
    fputs("CONFIG.SYS file evidence only. Actual disk buffer allocation is unknown.\n", output);
    if (whp_config_read(input, output, WHP_CONFIG_BUFFERS, &s))
        return 1;
    if (!s.found && !s.ambiguous)
        fputs("No explicit BUFFERS or BUFFERSHIGH found.\n", output);
    if (!whp_config_can_advise(&s, output, profile))
        return 0;
    if (!s.found) {
        fputs("Keep the DOS default unless a workload needs tuning.\n", output);
        return 0;
    }
    if (s.high && profile == WHP_DOS_PROFILE_622) {
        fputs("MS-DOS 6.22 uses BUFFERS. Verify BUFFERSHIGH against the boot DOS.\n", output);
        return 0;
    }
    if (s.malformed || s.count < 1u || s.count > 99u || s.second > 8u) {
        fputs("Review BUFFERS=n[,m]. Use 1-99 disk buffers and 0-8 secondary buffers.\n", output);
        return 0;
    }
    fprintf(output, "Disk buffers: %u. Secondary buffers: %u%s.\n",
            s.count, s.second, s.has_second ? "" : " (default)");
    if (s.high)
        fputs("Upper memory requested. Verify placement after boot.\n", output);
    if (profile == WHP_DOS_PROFILE_622) {
        /* MS-DOS 6.22 HELP BUFFERS gives an approximate primary cost.
         * Do not add this to STACKS or assume the buffers occupy low RAM. */
        fprintf(output, "Primary buffers only: about %lu bytes. Check MEM /D /P.\n",
                (unsigned long)s.count * 532UL);
        if (s.count > 48u)
            fputs("The buffers may exceed HMA space and use conventional memory.\n", output);
        if (s.count > 10u)
            fputs("If SMARTDrive is active, consider fewer buffers.\n", output);
        else if (s.count < 10u)
            fputs("For slow file access without SMARTDrive, compare 10-20 disk buffers.\n", output);
    }
    fputs("Keep stable settings. Compare disk speed and free memory after one change.\n", output);
    return 0;
}
