/* Hardware-free configuration fixtures. No live startup files are used. */
#include "stacks.h"
#include "buffers.h"
#include <assert.h>
#include <string.h>

struct config_case {
    enum whp_dos_api_profile profile;
    const char *input, *wanted, *excluded;
};

static const struct config_case cases[] = {
    {WHP_DOS_PROFILE_622, "REM STACKS=0,0\r\n;STACKS=8,64\r\n",
     "No explicit", "Line "},
    {WHP_DOS_PROFILE_622, "DEVICE=C:\\PRIVATE.SYS\r\n stacks = 9, 128 ; note\r\n",
     "Line 2: STACKS=9,128", "PRIVATE"},
    {WHP_DOS_PROFILE_622, "STACKS=9,128", "STACKS=9,256 (+1152 bytes", "disabled"},
    {WHP_DOS_PROFILE_710, "STACKS=0,0", "disables DOS", "Review the directive"},
    {WHP_DOS_PROFILE_700, "STACKS 8,32", "STACKS=9,256 (+2048 bytes", "Review the directive"},
    {WHP_DOS_PROFILE_710, "stackshigh=16,128", "STACKSHIGH=16,256 (+2048 bytes", "Test STACKS="},
    {WHP_DOS_PROFILE_622, "STACKSHIGH=9,128", "6.22 uses STACKS", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=64,512", "32768 bytes", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=9,256", "interrupt hooks", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=9,0", "Review the directive", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=0,128", "Review the directive", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=7,128", "Review the directive", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=65,128", "Review the directive", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=8,31", "Review the directive", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=8,513", "Review the directive", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=65545,128", "unreadable", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=9,128stuff", "unreadable", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=9", "unreadable", "Test "},
    {WHP_DOS_PROFILE_622, "[menu]\n[one]\nSTACKS=9,128", "No single setting", "Test "},
    {WHP_DOS_PROFILE_622, "INCLUDE=extra\rSTACKS=0,0", "No single setting", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=9,128\nSTACKS=12,128", "No single setting", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS?=9,128", "No single setting", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=9,128\x1a" "STACKS=0,0", "1152 bytes", "No single setting"},
    {WHP_DOS_PROFILE_622, "STACKS=0,0", "STACKS=9,256 (+2304 bytes", "Review the directive"},
    {WHP_DOS_PROFILE_622, "STACKS", "unreadable", "Test "},
    {WHP_DOS_PROFILE_622, "STACKS=8,32\nSTACKS=8,32\nSTACKS=8,32\n"
     "STACKS=8,32\nSTACKS=8,32\nSTACKS=8,32\nSTACKS=8,32\nSTACKS=8,32\nSTACKS=8,32",
     "Additional directives omitted: 1", "Line 9"},
    {WHP_DOS_PROFILE_LEGACY, "STACKS=0,0", "No MS-DOS profile", "Test "},
    {WHP_DOS_PROFILE_OTHER, "STACKS=9,128", "No MS-DOS profile", "Test "},
    {WHP_DOS_PROFILE_UNVERIFIED, "", "No MS-DOS profile", "9,256"},
    {WHP_DOS_PROFILE_622, "BUFFERS=20\r\nSTACKS=9,128\r\nBUFFERS=10,2",
     "STACKS=9,256 (+1152 bytes", "BUFFERS"},
    {WHP_DOS_PROFILE_622, "?BUFFERS=20\nBUFFERS?=4,2\n!BUFFERSHIGH=1\nSTACKS=12,128",
     "STACKS=12,256 (+1536 bytes", "No single setting"},
    {WHP_DOS_PROFILE_622, "STACKS=9,128\nBUFFERS=0,999999",
     "STACKS=9,256 (+1152 bytes", "unreadable"},
    {WHP_DOS_PROFILE_622, "STACKS=9\nBUFFERS=10,2", "unreadable", "Test "},
    {WHP_DOS_PROFILE_622, "BUFFERS=10,2\n?STACKS=9,128", "No single setting", "Test "},
    {WHP_DOS_PROFILE_622, "BUFFERS=9,128 ; STACKS=0,0", "No explicit", "Line "},
    {WHP_DOS_PROFILE_710, "BUFFERSHIGH=20,8\rSTACKSHIGH=16,128",
     "STACKSHIGH=16,256 (+2048 bytes", "BUFFERS"}
};

static const struct config_case buffers[] = {
    {WHP_DOS_PROFILE_622, "REM BUFFERS=9\n;BUFFERS=5\nBUFFERSHIGHER=10\nSTACKS=9,128",
     "No explicit BUFFERS", "Line "},
    {WHP_DOS_PROFILE_622, "STACKS=9,128\r\n buffers = 15 ; PRIVATE",
     "Line 2: BUFFERS=15\n", "PRIVATE"},
    {WHP_DOS_PROFILE_622, "BUFFERS 1", "Secondary buffers: 0 (default)", "Review "},
    {WHP_DOS_PROFILE_622, "BUFFERS=10,0", "Secondary buffers: 0.", "(default)"},
    {WHP_DOS_PROFILE_622, "BUFFERS=20, 2 ; STACKS=9,128", "about 10640 bytes", "STACKS"},
    {WHP_DOS_PROFILE_622, "BUFFERS=99,8", "about 52668 bytes", "Review "},
    {WHP_DOS_PROFILE_622, "BUFFERS=49", "exceed HMA", "Review "},
    {WHP_DOS_PROFILE_622, "BUFFERS=48", "If SMARTDrive", "exceed HMA"},
    {WHP_DOS_PROFILE_622, "BUFFERS=5", "without SMARTDrive", "If SMARTDrive"},
    {WHP_DOS_PROFILE_622, "BUFFERS=0,0", "Review BUFFERS", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS=100", "Review BUFFERS", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS=15,9", "Review BUFFERS", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS=10,", "unreadable", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS=,4", "unreadable", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS=10,2,3", "unreadable", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS=65537,2", "unreadable", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS=10,65536", "unreadable", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS=20 STACKS=0,0", "unreadable", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS=20\nBUFFERSHIGH=30", "No single setting", "about "},
    {WHP_DOS_PROFILE_622, "BUFFERS?=20\nSTACKS=9,128", "No single setting", "about "},
    {WHP_DOS_PROFILE_622, "!BUFFERS=20", "No single setting", "about "},
    {WHP_DOS_PROFILE_622, "INCLUDE=other\nBUFFERS=20", "No single setting", "about "},
    {WHP_DOS_PROFILE_710, "[common]\nBUFFERSHIGH=10", "No single setting", "Upper memory"},
    {WHP_DOS_PROFILE_622, "BUFFERSHIGH=15", "6.22 uses BUFFERS", "about "},
    {WHP_DOS_PROFILE_710, "buffershigh = 30,8", "Upper memory requested", "about "},
    {WHP_DOS_PROFILE_700, "BUFFERS=30", "Disk buffers: 30", "SMARTDrive"},
    {WHP_DOS_PROFILE_OTHER, "BUFFERS=15,2", "No MS-DOS profile", "about "},
    {WHP_DOS_PROFILE_UNVERIFIED, "BUFFERS=0", "No MS-DOS profile", "Review "},
    {WHP_DOS_PROFILE_622, "?STACKS=9,128\rSTACKS=bad\rBUFFERS=10,1",
     "Secondary buffers: 1.", "STACKS"},
    {WHP_DOS_PROFILE_622, "BUFFERS=20\x1a" "BUFFERS=30", "about 10640", "No single setting"}
};

typedef int (*report_fn)(FILE *, FILE *, enum whp_dos_api_profile);

static void check(report_fn report, const char *data, size_t size, enum whp_dos_api_profile profile,
                  int status, const char *wanted, const char *excluded)
{
    FILE *in = tmpfile(), *out = tmpfile();
    char text[1024];
    size_t n;
    assert(in && out);
    assert(fwrite(data, 1, size, in) == size);
    rewind(in);
    assert(report(in, out, profile) == status);
    rewind(out);
    n = fread(text, 1, sizeof(text) - 1, out);
    assert(feof(out) && !ferror(out));
    text[n] = 0;
    if (!strstr(text, wanted) || strstr(text, excluded))
        fprintf(stderr, "Expected '%s' without '%s' in:\n%s", wanted, excluded, text);
    assert(strstr(text, wanted) && !strstr(text, excluded));
    fclose(out);
    fclose(in);
}

int main(void)
{
    static char data[65536];
    size_t i, j;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
        check(whp_stacks_report, cases[i].input, strlen(cases[i].input), cases[i].profile,
              0, cases[i].wanted, cases[i].excluded);
    check(whp_stacks_report, "STACKS=9,128\0", 13, WHP_DOS_PROFILE_622,
          1, "Incomplete scan", "Test ");
    for (j = 0; j < sizeof(buffers) / sizeof(buffers[0]); ++j)
        check(whp_buffers_report, buffers[j].input, strlen(buffers[j].input),
              buffers[j].profile, 0, buffers[j].wanted, buffers[j].excluded);
    check(whp_buffers_report, "BUFFERS=10\0", 11, WHP_DOS_PROFILE_622,
          1, "Incomplete scan", "about ");
    memset(data, ' ', 256);
    check(whp_buffers_report, data, 256, WHP_DOS_PROFILE_622, 1, "Incomplete scan", "about ");
    check(whp_stacks_report, data, 256, WHP_DOS_PROFILE_622, 1, "Incomplete scan", "Test ");
    memset(data, '\n', sizeof(data));
    check(whp_buffers_report, data, sizeof(data), WHP_DOS_PROFILE_622, 1, "Incomplete scan", "about ");
    check(whp_stacks_report, data, sizeof(data), WHP_DOS_PROFILE_622, 1, "Incomplete scan", "Test ");
    printf("DOS STACKS: %zu configuration cases passed\n", i + 3);
    printf("DOS BUFFERS: %zu configuration cases passed\n", j + 3);
    return 0;
}
