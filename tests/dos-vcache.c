#include "vcache.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const struct test {
    const char *input;
    enum whp_windows_profile profile;
    uint32_t ram;
    const char *wanted, *excluded;
} cases[] = {
    {"[vcache]\r\n maxfilecache = 32768 \r\nMinFileCache=0\r\n",
     WHP_WIN_98SE, 4096, "Do not raise it", "consider MaxFileCache="},
    {"[VCACHE]\nMaxFileCache=524288\n[386Enh]\nMaxPhysPage=40000",
     WHP_WIN_98SE, 4096, "1024 MiB ceiling", "MaxPhysPage separately"},
    {"[VCACHE]\nMaxFileCache=800000", WHP_WIN_98SE, 4096,
     "consider MaxFileCache=524288", "Do not raise it"},
    {"[386Enh]\nMaxPhysPage=80000", WHP_WIN_98SE, 4096,
     "MaxPhysPage=40000", "1024 MiB ceiling"},
    {"[VCACHE]\nMinFileCache=524289", WHP_WIN_98SE, 4096,
     "Review minimum first", "consider MaxFileCache"},
    {"[vcache]\nMinFileCache=100\nMaxFileCache=99", WHP_WIN_98SE, 64,
     "exceeds MaxFileCache", "consider MaxFileCache"},
    {"[vcache]\nMaxFileCache=0", WHP_WIN_98SE, 4096,
     "Explicit zero", "consider MaxFileCache"},
    {"[VCACHE]\nMaxFileCache=123\nmaxfilecache=456", WHP_WIN_98SE, 4096,
     "Ambiguous or malformed", "consider MaxFileCache"},
    {"[VCACHE]\n[vcache]\nMaxFileCache=456", WHP_WIN_98SE, 4096,
     "Ambiguous or malformed", "consider MaxFileCache"},
    {"[VCACHE]\nMaxFileCache=4294967296", WHP_WIN_98SE, 4096,
     "duplicate or unreadable", "consider MaxFileCache"},
    {"[VCACHE]\nMaxFileCache=-1", WHP_WIN_98SE, 4096,
     "unreadable", "consider MaxFileCache"},
    {"[VCACHE]\nMaxFileCache=0x80000", WHP_WIN_98SE, 4096,
     "unreadable", "consider MaxFileCache"},
    {"[VCACHE]\nMaxFileCache 524288", WHP_WIN_98SE, 4096,
     "unreadable", "consider MaxFileCache"},
    {"[VCACHE]\nMaxFileCache=512000 ;comment", WHP_WIN_98SE, 4096,
     "unreadable", "consider MaxFileCache"},
    {"[VCACHE]\nMaxFileCache=524288junk", WHP_WIN_98SE, 4096,
     "unreadable", "consider MaxFileCache"},
    {"[VCACHE]\n;MaxFileCache=999999\n[other]\nMaxFileCache=1",
     WHP_WIN_98SE, 4096, "MaxFileCache: not specified", "MaxFileCache: 1"},
    {"[other]\nMaxPhysPage=40000\n[VCACHE]\nMaxFileCache=32768",
     WHP_WIN_98SE, 4096, "MaxPhysPage: not specified", "1024 MiB ceiling"},
    {"[VCACHE]\nMaxFileCache=32768\nChunkSize=512", WHP_WIN_98SE, 256,
     "ChunkSize: 512 (raw setting)", "consider MaxFileCache"},
    {"[VCACHE]\n", WHP_WIN_98SE, 512,
     "No large-RAM cache cap inferred", "consider MaxFileCache"},
    {"[VCACHE]\n", WHP_WIN_98SE, 513,
     "consider MaxFileCache=524288", "No large-RAM cache cap inferred"},
    {"[VCACHE]\n", WHP_WIN_95, 4096,
     "consider MaxFileCache=524288", "MaxPhysPage=40000"},
    {"[VCACHE]\n", WHP_WIN_UNKNOWN, 0,
     "ONLY to Windows 95/98/98 SE/Me", "profile supplied by operator"},
    {"[VCACHE]\nMaxFileCache=56320", WHP_WIN_WFW311, 4096,
     "different cache implementation", "consider MaxFileCache"},
    {"[VCACHE]\nMaxFileCache=131072", WHP_WIN_ME, 64,
     "exceeds supplied installed RAM", "consider MaxFileCache"},
    {"[VCACHE]\n[386Enh]\nMaxPhysPage=fffffffff", WHP_WIN_98SE, 4096,
     "unreadable", "consider MaxFileCache"},
    {"[VCACHE\nMaxFileCache=1", WHP_WIN_98SE, 4096,
     "Ambiguous or malformed", "consider MaxFileCache"},
    {"[VCACHE]\nMaxFileCache=32768\x1a" "MaxFileCache=2000000",
     WHP_WIN_98SE, 4096, "Do not raise it", "duplicate"},
    {"[VCACHE]\nMaxFileCache=4294967295", WHP_WIN_98SE, 4096,
     "4294967295 KiB", "unreadable"},
    {"[VCACHE]\nMaxFileCache=32768\n[386Enh]\nMaxPhysPage=20000",
     WHP_WIN_98SE, 4096, "512 MiB ceiling", "MaxPhysPage separately"}
};
static void check(const char *data, size_t size, enum whp_windows_profile profile,
                  uint32_t ram, int status, const char *wanted, const char *excluded)
{
    FILE *in = tmpfile(), *out = tmpfile();
    char result[2048]; size_t n;
    assert(in && out);
    assert(fwrite(data, 1, size, in) == size);
    rewind(in);
    assert(whp_vcache_report(in, out, profile, ram) == status);
    rewind(out); n = fread(result, 1, sizeof(result)-1, out); result[n] = 0;
    if (!strstr(result, wanted) || strstr(result, excluded))
        fprintf(stderr, "Wanted %s without %s; got:\n%s", wanted, excluded, result);
    assert(strstr(result, wanted) && !strstr(result, excluded));
    fclose(in); fclose(out);
}
int main(void)
{
    static char long_file[65536];
    size_t i;
    uint32_t ram;
    enum whp_windows_profile profile;
    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i)
        check(cases[i].input, strlen(cases[i].input), cases[i].profile,
              cases[i].ram, 0, cases[i].wanted, cases[i].excluded);
    memset(long_file, ' ', 256);
    check(long_file, 256, WHP_WIN_98SE, 4096, 1, "Incomplete scan", "consider MaxFileCache");
    memset(long_file, '\n', sizeof(long_file));
    check(long_file, sizeof(long_file), WHP_WIN_98SE, 4096, 1,
          "Incomplete scan", "consider MaxFileCache");
    check("[VCACHE]\0", 9, WHP_WIN_98SE, 4096, 1, "Incomplete scan", "consider MaxFileCache");
    assert(whp_vcache_profile("98se", &profile) && profile == WHP_WIN_98SE);
    assert(!whp_vcache_profile("XP", &profile));
    assert(whp_vcache_ram("4096", &ram) && ram == 4096);
    assert(!whp_vcache_ram("4294967296", &ram));
    assert(!whp_vcache_ram("0", &ram));
    printf("DOS VCache: %zu SYSTEM.INI and argument fixtures passed\n", i + 8);
    return 0;
}
