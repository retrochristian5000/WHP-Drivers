/* Hardware-free configuration fixtures. No live startup files are used. */
#include "stacks.h"
#include "buffers.h"
#include "lastdrive.h"
#include "himem.h"
#include <assert.h>
#include <string.h>

struct config_case {
    enum whp_dos_api_profile profile;
    const char *input, *wanted, *excluded;
};

static const struct config_case cases[] = {
    {WHP_DOS_PROFILE_622, "LASTDRIVE?=D\nSTACKS=9,128\nLASTDRIVE=Z",
     "STACKS=9,256 (+1152 bytes", "LASTDRIVE"},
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
    {WHP_DOS_PROFILE_710, "LASTDRIVEHIGH=12\nBUFFERS=20,2\n?LASTDRIVE=Z",
     "Secondary buffers: 2.", "LASTDRIVE"},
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

static const struct config_case lastdrive[] = {
    {WHP_DOS_PROFILE_710, "LASTDRIVEHIGH=Z", "Z already covers every letter", "try LASTDRIVE"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=D\nLASTDRIVE=D", "No single setting", "needs "},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=E ;LASTDRIVE=F", "needs F, try LASTDRIVE=F", "Line 2"},
    {WHP_DOS_PROFILE_622, "REM LASTDRIVE=Z\n;LASTDRIVE=A\nLASTDRIVEHIGHER=M",
     "No explicit LASTDRIVE", "Line "},
    {WHP_DOS_PROFILE_622, "DEVICE=C:\\PRIVATE.SYS\r\n lastdrive = m ; note",
     "Line 2: LASTDRIVE=M", "PRIVATE"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=A", "1 letter slot starting at A", "slots"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE C", "needs D, try LASTDRIVE=D", "LASTDRIVEHIGH"},
    {WHP_DOS_PROFILE_710, "LASTDRIVE=Z", "Z already covers every letter", "needs "},
    {WHP_DOS_PROFILE_700, "LASTDRIVEHIGH=y", "needs Z, try LASTDRIVEHIGH=Z", "LASTDRIVE=Z"},
    {WHP_DOS_PROFILE_710, "lastdrivehigh = f", "Upper memory requested", "6.22"},
    {WHP_DOS_PROFILE_622, "LASTDRIVEHIGH=E", "6.22 uses LASTDRIVE", "needs "},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=", "unreadable", "Requested last"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=M:", "without a colon", "Requested last"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=MM", "unreadable", "Requested last"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=13", "unreadable", "Requested last"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=@", "unreadable", "Requested last"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=[", "unreadable", "Requested last"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=M,2", "unreadable", "Requested last"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=M STACKS=9,128", "unreadable", "Requested last"},
    {WHP_DOS_PROFILE_710, "LASTDRIVE=D\nLASTDRIVEHIGH=X", "No single setting", "needs "},
    {WHP_DOS_PROFILE_622, "[menu]\n[dos]\nLASTDRIVE=K", "No single setting", "needs "},
    {WHP_DOS_PROFILE_622, "INCLUDE=more\nLASTDRIVE=E", "No single setting", "needs "},
    {WHP_DOS_PROFILE_622, "LASTDRIVE?=C", "No single setting", "needs "},
    {WHP_DOS_PROFILE_622, "?LASTDRIVE=C", "No single setting", "needs "},
    {WHP_DOS_PROFILE_622, "BUFFERS?=7\rLASTDRIVE=M\rSTACKS=bad\rBUFFERS=8",
     "13 letter slots", "No single setting"},
    {WHP_DOS_PROFILE_622, "LASTDRIVE=E\x1a" "LASTDRIVE=Q", "needs F", "No single setting"},
    {WHP_DOS_PROFILE_OTHER, "LASTDRIVE=K", "No MS-DOS profile", "needs "},
    {WHP_DOS_PROFILE_UNVERIFIED, "LASTDRIVE=K", "No MS-DOS profile", "needs "},
    {WHP_DOS_PROFILE_LEGACY, "", "No MS-DOS profile", "Keep the DOS default"}
};

static const struct config_case himem[] = {
    {WHP_DOS_PROFILE_622, "DEVICE=C:\\DOS\\HIMEM.SYS /V",
     "Automatic handler selection", "Requested handler:"},
    {WHP_DOS_PROFILE_622, "device = c:\\DOS\\himem.sys /machine:ps2 /v",
     "Requested handler: 2", "DOS\\HIMEM"},
    {WHP_DOS_PROFILE_700, "DEVICE=HIMEM.SYS/M:17",
     "Requested handler: 17", "unreadable"},
    {WHP_DOS_PROFILE_710, "DEVICE=HIMEM.SYS /M:14 ; /M:4",
     "Requested handler: 14", "Requested handler: 4"},
    {WHP_DOS_PROFILE_622, "REM DEVICE=HIMEM.SYS /M:8\r\n;DEVICE=HIMEM.SYS /M:8\nDEVICE=OTHER.SYS /M:8",
     "No explicit HIMEM", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEMX.EXE /M:1\nDEVICE=NOTHIMEM.SYS /M:14\nDEVICE=HIMEM.SYS.BAK",
     "No explicit HIMEM", "Requested handler"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEM.SYS /M:0",
     "No handler recommendation", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEM.SYS /M:18",
     "No handler recommendation", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEM.SYS /M:65537",
     "No handler recommendation", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEM.SYS /M:ATX",
     "No handler recommendation", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEM.SYS /MACHINE:",
     "No handler recommendation", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEM.SYS /M=1",
     "No handler recommendation", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEM.SYS /M:1 /MACHINE:2",
     "No single setting", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICEHIGH=HIMEM.SYS /M:2",
     "Review syntax/placement", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEM.SYS /M:1\nDEVICE=HIMEM.SYS /M:1",
     "No single setting", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "?DEVICE=HIMEM.SYS /M:2",
     "No single setting", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "DEVICE?=HIMEM.SYS /M:2",
     "No single setting", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "[menu]\nDEVICE=HIMEM.SYS /M:1",
     "No single setting", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "INCLUDE=OTHER\nDEVICE=HIMEM.SYS /M:1",
     "No single setting", "For confirmed AT"},
    {WHP_DOS_PROFILE_OTHER, "DEVICE=HIMEM.SYS /M:1",
     "No MS-DOS profile", "For confirmed AT"},
    {WHP_DOS_PROFILE_UNVERIFIED, "DEVICE=HIMEM.SYS",
     "No MS-DOS profile", "For confirmed AT"},
    {WHP_DOS_PROFILE_622, "STACKS?=0,0\nDEVICE=C:HIMEM.SYS /M:at1",
     "Requested handler: 11", "No single setting"},
    {WHP_DOS_PROFILE_622, "DEVICE=HIMEM.SYS /M:8\x1a" "DEVICE=HIMEM.SYS /M:2",
     "Requested handler: 8", "No single setting"}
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

#define ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))

static void run_cases(const char *name, report_fn report,
                      const struct config_case *tests, size_t count,
                      const char *binary, size_t binary_size, const char *advice)
{
    static char data[65536];
    size_t i;
    for (i = 0; i < count; ++i)
        check(report, tests[i].input, strlen(tests[i].input), tests[i].profile,
              0, tests[i].wanted, tests[i].excluded);
    check(report, binary, binary_size, WHP_DOS_PROFILE_622, 1, "Incomplete scan", advice);
    memset(data, ' ', 256);
    check(report, data, 256, WHP_DOS_PROFILE_622, 1, "Incomplete scan", advice);
    memset(data, '\n', sizeof(data));
    check(report, data, sizeof(data), WHP_DOS_PROFILE_622, 1, "Incomplete scan", advice);
    printf("DOS %s: %zu configuration cases passed\n", name, count + 3);
}

int main(void)
{
    char input[] = "LASTDRIVE=a";
    char expected[48];
    int i;
    run_cases("STACKS", whp_stacks_report, cases, ARRAY_COUNT(cases),
              "STACKS=9,128", sizeof("STACKS=9,128"), "Test ");
    run_cases("BUFFERS", whp_buffers_report, buffers, ARRAY_COUNT(buffers),
              "BUFFERS=10", sizeof("BUFFERS=10"), "about ");
    run_cases("LASTDRIVE", whp_lastdrive_report, lastdrive, ARRAY_COUNT(lastdrive),
              "LASTDRIVE=D", sizeof("LASTDRIVE=D"), "Requested last");
    for (i = 0; i < 26; ++i) {
        input[sizeof(input) - 2] = (char)('a' + i);
        snprintf(expected, sizeof(expected), "Requested last letter: %c (%d letter",
                 'A' + i, i + 1);
        check(whp_lastdrive_report, input, strlen(input), WHP_DOS_PROFILE_622,
              0, expected, "unreadable");
    }
    puts("DOS LASTDRIVE: all 26 letter counts passed");
    run_cases("HIMEM", whp_himem_report, himem, ARRAY_COUNT(himem),
              "DEVICE=HIMEM.SYS", sizeof("DEVICE=HIMEM.SYS"), "For confirmed AT");
    {
        static const char *names[] = {
            "AT","PS2","PT1CASCADE","HPVECTRA","ATT6300PLUS","ACER1100",
            "TOSHIBA","WYSE","TULIP","ZENITH","AT1","AT2","AT3","FASTHP",
            "IBM7552","BULLMICRAL","DELL","CSS","PHILIPS"
        };
        char line[80];
        unsigned int n;
        for (n = 0; n < ARRAY_COUNT(names); ++n) {
            snprintf(line, sizeof(line), "DEVICE=HIMEM.SYS /MACHINE:%s", names[n]);
            snprintf(expected, sizeof(expected), "Requested handler: %u",
                     n < 17 ? n + 1 : n == 17 ? 12 : 13);
            check(whp_himem_report, line, strlen(line), WHP_DOS_PROFILE_622,
                  0, expected, "unreadable");
        }
        for (n = 1; n <= 17; ++n) {
            snprintf(line, sizeof(line), "DEVICE=HIMEM.SYS /M:%u", n);
            snprintf(expected, sizeof(expected), "Requested handler: %u", n);
            check(whp_himem_report, line, strlen(line), WHP_DOS_PROFILE_622,
                  0, expected, "unreadable");
        }
        puts("DOS HIMEM: 19 aliases and 17 numbers passed");
    }
    return 0;
}
