/* Turn a survey into plain text. No Windows calls, so the host can test it. */
#include "whpr3d.h"

struct text { char at[120]; unsigned used; };

static void add(struct text *t, const char *from)
{
    while (*from && t->used < sizeof(t->at) - 1) t->at[t->used++] = *from++;
    t->at[t->used] = 0;
}

static void add_hex(struct text *t, uint32_t value, int digits)
{
    char out[9];
    int i;
    for (i = 0; i < digits; ++i)
        out[i] = "0123456789ABCDEF"[(value >> (4 * (digits - 1 - i))) & 15];
    out[digits] = 0;
    add(t, out);
}

static void pad(struct text *t, unsigned to)
{
    while (t->used < to) add(t, " ");
}

static void result_line(struct text *t, uint32_t result)
{
    static const char *const say[] = {
        "Registers read.",
        "STOPPED: its register address makes no sense.",
        "STOPPED: its memory access is switched off.",
        "STOPPED: more than one matching graphics chip.",
        "STOPPED: no Radeon HD 6410D found.",
        "STOPPED: Windows did not map its registers.",
        "STOPPED: the chip does not answer (every bit reads as one)."
    };
    add(t, result < sizeof(say) / sizeof(say[0]) ? say[result]
                                                : "STOPPED: unknown result.");
}

void whpr3d_print(const struct whpr3d_report *r,
                  void (*line)(void *context, const char *text), void *context)
{
    static const struct { unsigned note; const char *say; } notes[] = {
        {R3D_NOTE_BUSY, "NOTE: the drawing engine is busy already."},
        {R3D_NOTE_MEMORY_ODD, "WARNING: the video memory layout makes no sense."},
        {R3D_NOTE_NO_ANSWER, "WARNING: memory size or place does not answer."},
        {R3D_NOTE_PAGE_TABLES, "WARNING: page tables are on; the drawing test would refuse."},
        {R3D_NOTE_SCREEN_TILED, "NOTE: a screen is stored in tiles, not line by line."}
    };
    struct text t;
    unsigned i, found;
#define START() (t.used = 0, t.at[0] = 0)
#define END()   line(context, t.at)
    START(); add(&t, "WHP Radeon HD 6410D register survey (reads only)"); END();
    if (r->version != WHPR3D_VERSION) {
        line(context, "STOPPED: this program and WHPR3D.SYS are different versions.");
        return;
    }
    START(); result_line(&t, r->result); END();
    if (r->result == WHPR3D_NOT_FOUND || r->result == WHPR3D_NOT_ALONE) return;

    START(); add(&t, "PCI place: 00:"); add_hex(&t, r->devfn >> 3, 2);
    add(&t, "."); add_hex(&t, r->devfn & 7, 1); END();
    for (i = 0; i < 16; i += 4) {
        START(); add(&t, "PCI "); add_hex(&t, i * 4, 2); add(&t, ":");
        for (found = 0; found < 4; ++found) {
            add(&t, " ");
            add_hex(&t, r->pci[i + found], 8);
        }
        END();
    }
    if (r->result != WHPR3D_OK) return;
    for (i = 0; i < R3D_SURVEY_ROWS; ++i) {
        START(); add_hex(&t, r3d_survey[i].reg, 4); add(&t, "h  ");
        add_hex(&t, r->values[i], 8); add(&t, "  ");
        add(&t, r3d_survey[i].name); pad(&t, 54); add(&t, r3d_survey[i].asks); END();
    }
    for (i = 1; i <= 6; ++i) {
        enum r3d_plug plug = r3d_survey_plug(r->values, i);
        if (plug == R3D_PLUG_UNKNOWN) continue;
        START(); add(&t, "Plug-detect "); add_hex(&t, i, 1);
        add(&t, plug == R3D_PLUG_MONITOR ? ": a monitor answers" : ": nothing plugged in");
        END();
    }
    line(context, "WHPPROBE /D in plain DOS shows which port has which plug-detect number.");
    found = r3d_survey_notes(r->values);
    for (i = 0; i < sizeof(notes) / sizeof(notes[0]); ++i)
        if (found & notes[i].note) line(context, notes[i].say);
    line(context, "A clean survey does NOT mean that starting the 3D engine is safe.");
}
