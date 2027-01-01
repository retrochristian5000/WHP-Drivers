/* Hardware-free configuration fixtures. No live startup files are used. */
#include "stacks.h"
#include <assert.h>
#include <string.h>

static const struct {
    enum whp_dos_api_profile profile;
    const char *input, *wanted, *excluded;
} cases[] = {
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
    {WHP_DOS_PROFILE_UNVERIFIED, "", "No MS-DOS profile", "9,256"}
};

static void check(const char *data, size_t size, enum whp_dos_api_profile profile,
                  int status, const char *wanted, const char *excluded)
{
    FILE *in = tmpfile(), *out = tmpfile();
    char text[1024];
    size_t n;
    assert(in && out);
    assert(fwrite(data, 1, size, in) == size);
    rewind(in);
    assert(whp_stacks_report(in, out, profile) == status);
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
    size_t i;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
        check(cases[i].input, strlen(cases[i].input), cases[i].profile,
              0, cases[i].wanted, cases[i].excluded);
    check("STACKS=9,128\0", 13, WHP_DOS_PROFILE_622, 1, "Incomplete scan", "Test ");
    memset(data, ' ', 256);
    check(data, 256, WHP_DOS_PROFILE_622, 1, "Incomplete scan", "Test ");
    memset(data, '\n', sizeof(data));
    check(data, sizeof(data), WHP_DOS_PROFILE_622, 1, "Incomplete scan", "Test ");
    printf("DOS STACKS: %zu configuration cases passed\n", i + 3);
    return 0;
}
