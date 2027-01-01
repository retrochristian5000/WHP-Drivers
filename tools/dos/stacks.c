#include "stacks.h"
#include "config_sys.h"

static void advise(const struct whp_config_entry *s, FILE *out,
                   enum whp_dos_api_profile profile)
{
    unsigned int count = s->count, bytes = s->second;
    const char *key = s->high ? "STACKSHIGH" : "STACKS";
    if (!s->found && !s->ambiguous)
        fputs("No explicit STACKS or STACKSHIGH found.\n", out);
    if (!whp_config_can_advise(s, out, profile))
        return;
    fputs("MS-DOS reference for hardware interrupt stacks only.\n", out);
    if (!s->found) {
        fputs("If stable, leave the default. For Internal Stack Overflow,\n"
              "test STACKS=9,256 after backing up the boot file.\n", out);
        return;
    }
    if (s->high && profile == WHP_DOS_PROFILE_622) {
        fputs("MS-DOS 6.22 uses STACKS. Verify STACKSHIGH against the boot DOS.\n", out);
        return;
    }
    if (s->malformed || ((count || bytes) &&
        (count < 8u || count > 64u || bytes < 32u || bytes > 512u))) {
        fputs("Review the directive. Use 0,0 or 8-64 stacks of 32-512 bytes.\n"
              "Example with switching enabled: STACKS=9,128.\n", out);
        return;
    }
    if (!count)
        fputs("0,0 disables DOS interrupt stack switching.\n", out);
    else
        fprintf(out, "Stack storage: %lu bytes before overhead.\n",
                (unsigned long)count * bytes);
    fputs("Keep stable settings. The advice below is for Internal Stack Overflow only.\n", out);
    if (bytes < 256u) {
        unsigned int trial = count < 9u ? 9u : count;
        fprintf(out, "  Back up first. Test %s=%u,256 (+%lu bytes before overhead).\n",
                key, trial, (unsigned long)trial * 256u - (unsigned long)count * bytes);
    } else {
        fputs("  Check interrupt hooks, TSRs and recent driver changes first.\n"
              "  No size increase inferred from the hardware inventory.\n", out);
    }
}

int whp_stacks_report(FILE *input, FILE *output, enum whp_dos_api_profile profile)
{
    struct whp_config_entry scan;
    fputs("CONFIG.SYS file evidence only. Live interrupt stack use is unknown.\n", output);
    if (whp_config_read(input, output, WHP_CONFIG_STACKS, &scan))
        return 1;
    advise(&scan, output, profile);
    return 0;
}
