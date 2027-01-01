/* CONFIG.SYS evidence only. Do not execute commands or guess a boot menu. */
#include "stacks.h"
#include <string.h>

struct stack_scan {
    unsigned int count, bytes, high, found, ambiguous, malformed;
};

static const char *skip_space(const char *p)
{
    while (*p == ' ' || *p == '\t')
        ++p;
    return p;
}

static int decimal(const char **cursor, unsigned int *value)
{
    const char *p = skip_space(*cursor);
    unsigned int n = 0, digit;

    if (*p < '0' || *p > '9')
        return 0;
    while (*p >= '0' && *p <= '9') {
        digit = (unsigned int)(*p++ - '0');
        if (n > (65535u - digit) / 10u)
            return 0;
        n = n * 10u + digit;
    }
    *cursor = skip_space(p);
    *value = n;
    return 1;
}

static void inspect_line(char *line, unsigned long number,
                         struct stack_scan *scan, FILE *out)
{
    const char *p;
    char *c;
    unsigned int count, bytes;
    int high;

    for (c = line; *c; ++c)
        if (*c >= 'a' && *c <= 'z')
            *c = (char)(*c - 'a' + 'A');
    p = skip_space(line);
    if (*p == '[' || *p == '?' || *p == '!' ||
        (strncmp(p, "INCLUDE", 7) == 0 && strchr("= \t?", p[7]))) {
        scan->ambiguous = 1;
        return;
    }
    high = strncmp(p, "STACKSHIGH", 10) == 0;
    if (!high && strncmp(p, "STACKS", 6) != 0)
        return;
    p += high ? 10 : 6;
    if (!strchr("= \t?", *p))
        return;
    p = skip_space(p);
    if (*p == '?') {
        scan->ambiguous = 1;
        p = skip_space(p + 1);
    }
    if (*p == '=')
        ++p;
    ++scan->found;
    if (scan->found > 1u)
        scan->ambiguous = 1;
    if (scan->found > 8u)
        return;
    fprintf(out, "  Line %lu: %s", number, high ? "STACKSHIGH" : "STACKS");
    if (!decimal(&p, &count) || *p != ',') {
        scan->malformed = 1;
    } else {
        ++p;
        if (decimal(&p, &bytes) && (!*p || *p == ';')) {
            fprintf(out, "=%u,%u\n", count, bytes);
            scan->count = count;
            scan->bytes = bytes;
            scan->high = high;
            return;
        }
        scan->malformed = 1;
    }
    fputs(" has an unreadable count,size pair.\n", out);
}

static void advise(const struct stack_scan *s, FILE *out,
                   enum whp_dos_api_profile profile)
{
    unsigned int count = s->count, bytes = s->bytes;
    const char *key = s->high ? "STACKSHIGH" : "STACKS";
    if (s->found > 8u)
        fprintf(out, "  Additional directives omitted: %u\n", s->found - 8u);
    if (s->ambiguous) {
        fputs("Check the selected boot section, includes and repeated commands.\n"
              "No single setting assumed. No automatic recommendation.\n", out);
        return;
    }
    if (!s->found)
        fputs("No explicit STACKS or STACKSHIGH found.\n", out);
    if (profile != WHP_DOS_PROFILE_622 && profile != WHP_DOS_PROFILE_700 &&
        profile != WHP_DOS_PROFILE_710) {
        fputs("No MS-DOS profile match. Check this DOS version's own manual.\n", out);
        return;
    }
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
    struct stack_scan scan = {0};
    char line[256];
    unsigned long number = 1, length = 0;
    unsigned int used = 0;
    int ch, cr = 0;

    fputs("CONFIG.SYS file evidence only. Live interrupt stack use is unknown.\n", output);
    while ((ch = fgetc(input)) != EOF && ch != 0x1a) {
        if (++length > 65535UL || ch == 0)
            goto incomplete;
        if (ch == '\n' && cr) {
            cr = 0;
            continue;
        }
        cr = ch == '\r';
        if (cr || ch == '\n') {
            line[used] = 0;
            inspect_line(line, number++, &scan, output);
            used = 0;
        } else {
            if (used >= sizeof(line) - 1u)
                goto incomplete;
            line[used++] = (char)ch;
        }
    }
    if (ferror(input))
        goto incomplete;
    if (used) {
        line[used] = 0;
        inspect_line(line, number, &scan, output);
    }
    advise(&scan, output, profile);
    return 0;

incomplete:
    fputs("Incomplete scan (read error, binary data or size limit). No advice.\n", output);
    return 1;
}
