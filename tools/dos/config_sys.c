/* Read CONFIG.SYS without executing commands or selecting a boot menu. */
#include "config_sys.h"
#include <string.h>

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

static int separator(char ch)
{
    return !ch || ch == '=' || ch == ' ' || ch == '\t' || ch == '?';
}

const char *whp_config_name(enum whp_config_key key)
{
    switch (key) {
    case WHP_CONFIG_STACKS: return "STACKS";
    case WHP_CONFIG_BUFFERS: return "BUFFERS";
    case WHP_CONFIG_LASTDRIVE: return "LASTDRIVE";
    case WHP_CONFIG_HIMEM: return "HIMEM";
    }
    return "";
}

/* Q72302: names are explicit historical handler aliases, not detected
 * machine identities. A matching CPU, HP/Dell brand, or port 92h is not
 * enough to choose one of them. */
static unsigned int machine_number(const char *p, size_t n)
{
    static const struct { const char *name; unsigned int number; } aliases[] = {
        {"AT",1}, {"PS2",2}, {"PT1CASCADE",3}, {"HPVECTRA",4},
        {"ATT6300PLUS",5}, {"ACER1100",6}, {"TOSHIBA",7}, {"WYSE",8},
        {"TULIP",9}, {"ZENITH",10}, {"AT1",11}, {"AT2",12}, {"CSS",12},
        {"AT3",13}, {"PHILIPS",13}, {"FASTHP",14}, {"IBM7552",15},
        {"BULLMICRAL",16}, {"DELL",17}
    };
    unsigned int value = 0;
    size_t i;
    if (!n)
        return 0;
    if (*p >= '0' && *p <= '9') {
        for (i = 0; i < n; ++i) {
            if (p[i] < '0' || p[i] > '9' || value > 17u)
                return 0;
            value = value * 10u + (unsigned int)(p[i] - '0');
        }
        return value <= 17u ? value : 0;
    }
    for (i = 0; i < sizeof(aliases) / sizeof(aliases[0]); ++i)
        if (strlen(aliases[i].name) == n && !strncmp(aliases[i].name, p, n))
            return aliases[i].number;
    return 0;
}

static void inspect_himem(const char *p, unsigned long number, int conditional,
                          struct whp_config_entry *entry, FILE *out)
{
    const char *base, *start, *end;
    unsigned int machine = 0, switches = 0;
    int high = 0, malformed = 0;
    if (strncmp(p, "DEVICE", 6))
        return;
    p += 6;
    if (!strncmp(p, "HIGH", 4)) {
        high = 1;
        p += 4;
    }
    if (!separator(*p))
        return;
    p = skip_space(p);
    if (*p == '?') {
        conditional = 1;
        p = skip_space(p + 1);
    }
    if (*p == '=')
        ++p;
    p = skip_space(p);
    /* Only recognize the exact basename; paths and other driver arguments
     * are never echoed. Quoted/renamed drivers and DEVICEHIGH placement
     * parameters are not assumed to be a boot-time HIMEM invocation. */
    base = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '/' && *p != ';') {
        if (*p == '\\' || *p == ':')
            base = p + 1;
        ++p;
    }
    if (p - base != 9 || strncmp(base, "HIMEM.SYS", 9))
        return;
    ++entry->found;
    if (conditional || entry->found > 1u)
        entry->ambiguous = 1;
    if (entry->found > 8u)
        return;
    while (*(p = skip_space(p)) && *p != ';') {
        if (*p++ != '/') {
            malformed = 1;
            break;
        }
        start = p;
        while (*p && *p != ':' && *p != '/' && *p != ';' &&
               *p != ' ' && *p != '\t' && *p != '=')
            ++p;
        end = p;
        if ((end - start == 1 && *start == 'M') ||
            (end - start == 7 && !strncmp(start, "MACHINE", 7))) {
            ++switches;
            if (*p != ':') {
                malformed = 1;
            } else {
                start = ++p;
                while (*p && *p != '/' && *p != ';' &&
                       *p != ' ' && *p != '\t')
                    ++p;
                machine = machine_number(start, (size_t)(p - start));
                if (!machine)
                    malformed = 1;
            }
        }
        while (*p && *p != '/' && *p != ';' &&
               *p != ' ' && *p != '\t')
            ++p;
    }
    if (switches > 1u)
        entry->ambiguous = 1;
    entry->count = machine;
    entry->has_second = switches != 0u;
    entry->high = high;
    if (malformed)
        entry->malformed = 1;
    fprintf(out, "  Line %lu: %s HIMEM", number, high ? "DEVICEHIGH" : "DEVICE");
    if (malformed || switches > 1u)
        fputs(" unreadable/repeated switch\n", out);
    else if (switches)
        fprintf(out, " /M:%u\n", machine);
    else
        fputs(" automatic\n", out);
}

static void inspect_line(char *line, unsigned long number, enum whp_config_key key,
                         struct whp_config_entry *entry, FILE *out)
{
    const char *name = whp_config_name(key);
    size_t len = strlen(name);
    const char *p;
    char *c;
    unsigned int count, second = 0;
    int conditional = 0, high, has_second;

    for (c = line; *c; ++c)
        if (*c >= 'a' && *c <= 'z')
            *c = (char)(*c - 'a' + 'A');
    p = skip_space(line);
    while (*p == '?' || *p == '!') {
        conditional = 1;
        p = skip_space(p + 1);
    }
    /* Sections and includes affect the whole file. Command-level flags
     * and duplicates affect only the exact family being reviewed. */
    if (*p == '[' || (strncmp(p, "INCLUDE", 7) == 0 && separator(p[7]))) {
        entry->ambiguous = 1;
        return;
    }
    if (key == WHP_CONFIG_HIMEM) {
        inspect_himem(p, number, conditional, entry, out);
        return;
    }
    if (strncmp(p, name, len) != 0)
        return;
    p += len;
    high = strncmp(p, "HIGH", 4) == 0;
    if (high)
        p += 4;
    if (!separator(*p))
        return;
    p = skip_space(p);
    if (*p == '?') {
        conditional = 1;
        p = skip_space(p + 1);
    }
    if (*p == '=')
        ++p;
    ++entry->found;
    if (conditional || entry->found > 1u)
        entry->ambiguous = 1;
    if (entry->found > 8u)
        return;
    fprintf(out, "  Line %lu: %s%s", number, name, high ? "HIGH" : "");
    if (key == WHP_CONFIG_LASTDRIVE) {
        p = skip_space(p);
        if (*p >= 'A' && *p <= 'Z') {
            int letter = *p++;
            p = skip_space(p);
            if (!*p || *p == ';') {
                entry->count = (unsigned int)(letter - 'A' + 1);
                entry->high = high;
                fprintf(out, "=%c\n", letter);
                return;
            }
        }
        entry->malformed = 1;
        fputs(" unreadable\n", out);
        return;
    }
    if (!decimal(&p, &count))
        goto malformed;
    has_second = *p == ',';
    if (has_second) {
        ++p;
        if (!decimal(&p, &second))
            goto malformed;
    } else if (key == WHP_CONFIG_STACKS) {
        goto malformed;
    }
    if (*p && *p != ';')
        goto malformed;
    fprintf(out, "=%u", count);
    if (has_second)
        fprintf(out, ",%u", second);
    fputc('\n', out);
    entry->count = count;
    entry->second = second;
    entry->has_second = has_second;
    entry->high = high;
    return;

malformed:
    entry->malformed = 1;
    /* A repeated directive can appear eight times on a 40-column page. */
    fputs(" unreadable\n", out);
}

int whp_config_can_advise(const struct whp_config_entry *entry, FILE *out,
                          enum whp_dos_api_profile profile)
{
    if (entry->ambiguous) {
        fputs("Check boot sections, includes, conditional or repeated commands.\n"
              "No single setting assumed. No automatic recommendation.\n", out);
        return 0;
    }
    if (profile != WHP_DOS_PROFILE_622 && profile != WHP_DOS_PROFILE_700 &&
        profile != WHP_DOS_PROFILE_710) {
        fputs("No MS-DOS profile match. Check this DOS version's own manual.\n", out);
        return 0;
    }
    return 1;
}

int whp_config_read(FILE *input, FILE *output, enum whp_config_key key,
                    struct whp_config_entry *entry)
{
    char line[256];
    unsigned long number = 1, length = 0;
    unsigned int used = 0;
    int ch, cr = 0;

    memset(entry, 0, sizeof(*entry));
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
            inspect_line(line, number++, key, entry, output);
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
        inspect_line(line, number, key, entry, output);
    }
    if (entry->found > 8u)
        fprintf(output, "  Additional directives omitted: %u\n", entry->found - 8u);
    return 0;

incomplete:
    fputs("Incomplete scan (read error, binary data or size limit). No advice.\n", output);
    return 1;
}
