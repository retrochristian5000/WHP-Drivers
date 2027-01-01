/* The register survey and its report, without Windows or a Radeon. */
#include <stdio.h>
#include <string.h>
#include "whpr3d.h"

static uint32_t chip[R3D_SURVEY_SPACE / 4];
static int reads, failures, checks;
static char page[8192];

static void check(int ok, const char *what)
{
    ++checks;
    if (!ok) { ++failures; printf("FAIL %s\n", what); }
}

static uint32_t read_chip(void *context, uint32_t reg)
{
    (void)context;
    ++reads;
    return reg < R3D_SURVEY_SPACE && !(reg & 3) ? chip[reg / 4] : 0;
}

static void line(void *context, const char *text)
{
    (void)context;
    check(strlen(text) < 119, "report line cut short");
    strcat(page, text);
    strcat(page, "\n");
}

static unsigned notes_with(uint32_t reg, uint32_t value)
{
    uint32_t values[R3D_SURVEY_ROWS], keep = chip[reg / 4];
    chip[reg / 4] = value;
    r3d_survey_run(read_chip, 0, values);
    chip[reg / 4] = keep;
    return r3d_survey_notes(values);
}

static const char *print(const struct whpr3d_report *r)
{
    page[0] = 0;
    whpr3d_print(r, line, 0);
    return page;
}

int main(void)
{
    struct whpr3d_report r;
    int i, j;
    for (i = 0; i < R3D_SURVEY_ROWS; ++i) {
        check(r3d_survey[i].reg < R3D_SURVEY_SPACE && !(r3d_survey[i].reg & 3), "offset");
        for (j = 0; j < i; ++j) check(r3d_survey[i].reg != r3d_survey[j].reg, "register twice");
    }
    for (i = 1; i < R3D_SURVEY_ROWS; ++i) { /* ABC by name, then by screen */
        const char *a = r3d_survey[i - 1].name, *b = r3d_survey[i].name;
        int order = strcmp(a[1] == ':' ? a + 2 : a, b[1] == ':' ? b + 2 : b);
        check(order < 0 || (!order && a[0] < b[0]), "ABC order");
    }
    chip[0x5428 / 4] = 512u << 20;     /* as a healthy, idle chip would say */
    chip[0x2024 / 4] = 0x001F0000u;
    chip[0x6800 / 4] = 1;
    check(!notes_with(0x3F00, 0), "healthy chip has no notes");
    check(notes_with(0x8010, 1u << 31) == R3D_NOTE_BUSY, "busy");
    check(notes_with(0x1410, 1) == R3D_NOTE_PAGE_TABLES, "page tables");
    check(notes_with(0x2024, 0x00000000u) == R3D_NOTE_MEMORY_ODD, "memory too small a window");
    check(notes_with(0x5428, 0) == R3D_NOTE_MEMORY_ODD, "no memory");
    check(notes_with(0x5428, 0xFFFFFFFFu) == R3D_NOTE_NO_ANSWER, "memory size silent");
    check(notes_with(0x6804, 2u << 20) == R3D_NOTE_SCREEN_TILED, "tiled screen 1");
    check(!notes_with(0x6804, 1u << 20), "aligned lines are not tiles");
    check(!notes_with(0x7404, 2u << 20), "screen 2 is off");

    chip[0x6024 / 4] = 1u << 28;       /* plug 1: on, monitor there */
    chip[0x601C / 4] = 2;
    chip[0x6030 / 4] = 1u << 28;       /* plug 2: on, nothing there */
    chip[0x6034 / 4] = 2;              /* plug 3: off, so its answer is void */
    memset(&r, 0, sizeof(r));
    check(strstr(print(&r), "different versions") != 0, "empty answer");
    r.version = WHPR3D_VERSION;
    r.devfn = 8;
    r.pci[0] = 0x96441002u;
    check(r3d_survey_run(read_chip, 0, r.values), "chip answers");
    print(&r);
    check(strstr(page, "PCI place: 00:01.0") && strstr(page, "PCI 00: 96441002") &&
          strstr(page, "5428h  20000000  CONFIG_MEMSIZE") && strstr(page, "does NOT mean"), "report");
    for (i = 0; i < R3D_SURVEY_ROWS; ++i) check(strstr(page, r3d_survey[i].name) != 0, "row");
    check(strstr(page, "Plug-detect 1: a monitor") && strstr(page, "Plug-detect 2: nothing") &&
          !strstr(page, "Plug-detect 3:") && !strstr(page, "Plug-detect 4:"), "plug-detect lines");
    check(r3d_survey_plug(r.values, 0) == R3D_PLUG_UNKNOWN &&
          r3d_survey_plug(r.values, 7) == R3D_PLUG_UNKNOWN, "no such plug-detect");
    chip[0x8010 / 4] = 0xFFFFFFFFu;
    reads = 0;
    check(!r3d_survey_run(read_chip, 0, r.values) && reads == 1, "silent chip is read once");
    for (i = 1; i < 9; ++i) {
        r.result = (uint32_t)i;
        check(strstr(print(&r), "STOPPED") && !strstr(page, "CONFIG_MEMSIZE"), "refusal shown");
    }
    printf("%s: register survey, %d checks, %d failed\n", failures ? "FAIL" : "PASS",
           checks, failures);
    return failures != 0;
}
