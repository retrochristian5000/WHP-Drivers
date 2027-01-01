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
    }
    return "";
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
        fputs(" has an unreadable drive letter.\n", out);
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
    fputs(key == WHP_CONFIG_STACKS ? " has an unreadable count,size pair.\n" :
                                    " has unreadable buffer counts.\n", out);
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
