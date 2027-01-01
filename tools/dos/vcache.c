/* Read-only SYSTEM.INI evidence. Deliberately never select an INI file
 * or Windows release by the running DOS kernel's version. */
#include "vcache.h"
#include <string.h>

#define CACHE_LIMIT 524288UL
enum { MINIMUM, MAXIMUM, CHUNK, PHYS, KEY_COUNT };
static const char *const keys[] = {
    "MINFILECACHE", "MAXFILECACHE", "CHUNKSIZE", "MAXPHYSPAGE"
};
static const char *const labels[] = {
    "MinFileCache", "MaxFileCache", "ChunkSize", "MaxPhysPage"
};
struct value {
    uint32_t number;
    unsigned int seen, malformed;
};
struct scan {
    struct value value[KEY_COUNT];
    unsigned int section, vcache, enhanced, ambiguous;
};

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}
static int equal(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b))
        ++a, ++b;
    return !*a && !*b;
}
static char *trim(char *s)
{
    char *end;
    while (*s == ' ' || *s == '\t')
        ++s;
    end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t'))
        *--end = 0;
    return s;
}
static int number(const char *p, unsigned int radix, uint32_t *out)
{
    uint32_t n = 0;
    unsigned int digit;
    if (!*p)
        return 0;
    while (*p) {
        char c = upper(*p++);
        if (c >= '0' && c <= '9')
            digit = (unsigned int)(c - '0');
        else if (c >= 'A' && c <= 'F')
            digit = (unsigned int)(c - 'A' + 10);
        else
            return 0;
        if (digit >= radix || n > (UINT32_MAX - digit) / radix)
            return 0;
        n = n * radix + digit;
    }
    *out = n;
    return 1;
}
int whp_vcache_ram(const char *text, uint32_t *mib)
{
    return number(text, 10u, mib) && *mib != 0;
}
int whp_vcache_profile(const char *name, enum whp_windows_profile *profile)
{
    if (equal(name, "WFW311")) *profile = WHP_WIN_WFW311;
    else if (equal(name, "95")) *profile = WHP_WIN_95;
    else if (equal(name, "98")) *profile = WHP_WIN_98;
    else if (equal(name, "98SE")) *profile = WHP_WIN_98SE;
    else if (equal(name, "ME")) *profile = WHP_WIN_ME;
    else if (equal(name, "UNKNOWN")) *profile = WHP_WIN_UNKNOWN;
    else return 0;
    return 1;
}
static void inspect(char *line, struct scan *s)
{
    char *p = trim(line), *end;
    unsigned int i;
    struct value *v;
    if (!*p || *p == ';')
        return;
    if (*p == '[') {
        s->section = 0;
        end = strchr(p + 1, ']');
        if (!end) {
            s->ambiguous = 1;
            return;
        }
        *end++ = 0;
        if (*trim(end)) {
            s->ambiguous = 1;
            return;
        }
        p = trim(p + 1);
        if (equal(p, "VCACHE")) {
            s->section = 1;
            if (++s->vcache > 1u) s->ambiguous = 1;
        } else if (equal(p, "386ENH")) {
            s->section = 2;
            if (++s->enhanced > 1u) s->ambiguous = 1;
        }
        return;
    }
    if (!s->section)
        return;
    end = strchr(p, '=');
    if (!end) {
        /* A malformed recognized key must not be mistaken for an absent key. */
        end = p;
        while (*end && *end != ' ' && *end != '\t')
            ++end;
        *end = 0;
        for (i = 0; i < KEY_COUNT; ++i)
            if ((s->section == 2) == (i == PHYS) && equal(keys[i], p)) {
                ++s->value[i].seen;
                s->value[i].malformed = 1;
            }
        return;
    }
    *end++ = 0;
    p = trim(p);
    for (i = 0; i < KEY_COUNT; ++i) {
        if ((s->section == 2) != (i == PHYS) || !equal(keys[i], p))
            continue;
        v = &s->value[i];
        if (++v->seen > 1u)
            s->ambiguous = 1;
        /* Do not silently strip inline comments or numeric junk;
         * different INI readers need not agree on those values. */
        if (!number(trim(end), i == PHYS ? 16u : 10u, &v->number))
            v->malformed = 1;
        break;
    }
}
static int read_ini(FILE *input, struct scan *s)
{
    char line[256];
    unsigned long length = 0;
    unsigned int used = 0;
    int ch, cr = 0;
    memset(s, 0, sizeof(*s));
    while ((ch = fgetc(input)) != EOF && ch != 0x1a) {
        if (++length > 65535UL || ch == 0)
            return 0;
        if (ch == '\n' && cr) {
            cr = 0;
            continue;
        }
        cr = ch == '\r';
        if (cr || ch == '\n') {
            line[used] = 0;
            inspect(line, s);
            used = 0;
        } else {
            if (used >= sizeof(line)-1u)
                return 0;
            line[used++] = (char)ch;
        }
    }
    if (ferror(input))
        return 0;
    if (used) {
        line[used] = 0;
        inspect(line, s);
    }
    return 1;
}
int whp_vcache_report(FILE *input, FILE *out, enum whp_windows_profile profile,
                      uint32_t ram_mib)
{
    struct scan s;
    unsigned int i;
    const struct value *min, *max, *phys;
    int bad = 0;
    fputs("SYSTEM.INI file evidence only; live cache unknown.\n", out);
    if (!read_ini(input, &s)) {
        fputs("Incomplete scan. No recommendation.\n", out);
        return 1;
    }
    if (!s.vcache)
        fputs("No [VCACHE] section found.\n", out);
    for (i = 0; i < KEY_COUNT; ++i) {
        const struct value *v = &s.value[i];
        fprintf(out, "  %s: ", labels[i]);
        if (v->seen > 1u || v->malformed) {
            fputs("duplicate or unreadable\n", out);
            bad = 1;
        } else if (!v->seen) {
            fputs("not specified\n", out);
        } else if (i == PHYS) {
            fprintf(out, "%lXh pages (4 KiB each; %lu MiB ceiling)\n",
                    (unsigned long)v->number, (unsigned long)(v->number / 256u));
        } else {
            fprintf(out, "%lu%s\n", (unsigned long)v->number,
                    i == CHUNK ? " (raw setting)" : " KiB");
        }
    }
    if (s.ambiguous || bad) {
        fputs("Ambiguous or malformed INI. No recommendation.\n", out);
        return 0;
    }
    min = &s.value[MINIMUM]; max = &s.value[MAXIMUM]; phys = &s.value[PHYS];
    if (min->seen && max->seen && max->number && min->number > max->number) {
        fputs("MinFileCache exceeds MaxFileCache. Review both before changing either.\n", out);
        return 0;
    }
    if ((max->seen && !max->number) || (phys->seen && !phys->number)) {
        fputs("Explicit zero needs release-specific verification. No recommendation.\n", out);
        return 0;
    }
    if (profile == WHP_WIN_WFW311) {
        fputs("WFW 3.11 uses a different cache implementation; no Windows 9x size advice.\n", out);
        return 0;
    }
    if (profile == WHP_WIN_UNKNOWN)
        fputs("Windows release unverified; the following applies ONLY to Windows 95/98/98 SE/Me.\n", out);
    else
        fputs("Windows 9x profile supplied by operator (not detected).\n", out);
    if (ram_mib)
        fprintf(out, "  Installed RAM supplied: %lu MiB (not Windows-accessible RAM).\n",
                (unsigned long)ram_mib);
    else
        fputs("  Installed RAM unspecified; see WHPPROBE /M.\n", out);

    if (max->seen && max->number <= CACHE_LIMIT) {
        fputs("Existing MaxFileCache is within KB253912's 512 MiB ceiling. Do not raise it.\n", out);
    } else if (ram_mib && ram_mib <= 512UL) {
        fputs("No large-RAM cache cap inferred; retain working settings.\n", out);
    } else if (min->seen && min->number > CACHE_LIMIT) {
        fputs("MinFileCache exceeds the documented ceiling. Review minimum first; no standalone cap.\n", out);
    } else {
        fputs("For >512 MiB and VCache-related startup or DOS-box failures, back up first.\n"
              "KB253912: under [VCACHE], consider MaxFileCache=524288 or less.\n", out);
    }
    if (ram_mib && min->seen &&
        (uint64_t)min->number > (uint64_t)ram_mib * 1024u)
        fputs("MinFileCache exceeds supplied installed RAM; review.\n", out);
    if (ram_mib && max->seen &&
        (uint64_t)max->number > (uint64_t)ram_mib * 1024u)
        fputs("MaxFileCache exceeds supplied installed RAM; review.\n", out);
    if (profile == WHP_WIN_98 || profile == WHP_WIN_98SE || profile == WHP_WIN_ME ||
        profile == WHP_WIN_UNKNOWN) {
        if ((!ram_mib || ram_mib > 1024UL) &&
            (!phys->seen || phys->number > 0x40000UL))
            fputs("For confirmed 98/98 SE/Me with >1 GiB, review [386Enh] MaxPhysPage separately.\n"
                  "KB304943: MaxPhysPage=40000 (hex) caps Windows at 1 GiB; VCache alone is not a fix.\n", out);
    }
    fputs("Do not force ChunkSize or a minimum cache without workload evidence.\n"
          "No changes made; verify actual Windows version before editing.\n", out);
    return 0;
}
