/* Radeon HD 6410D register survey: which registers to read, and what they say.
 *
 * Reads only. One list for the WDM driver, its report and later the DOS tool.
 * Every offset is below 10000h, so a mapped register area needs no index
 * register, and therefore no write at all. C89.
 */
#ifndef WHP_R3D_SURVEY_H
#define WHP_R3D_SURVEY_H

#include <stdint.h>

#define R3D_SURVEY_ROWS  39
#define R3D_SURVEY_SPACE 0x10000uL /* bytes of register area it needs */

struct r3d_survey_row {
    uint32_t reg;
    const char *name;  /* as in Linux; "1:" and "2:" are the two screens */
    const char *asks;
};

/* In ABC order. */
extern const struct r3d_survey_row r3d_survey[R3D_SURVEY_ROWS];

typedef uint32_t (*r3d_survey_read)(void *context, uint32_t reg);

/* What stands out. None of these means that starting the engine is safe. */
enum r3d_survey_note {
    R3D_NOTE_BUSY = 1,          /* something is drawing already */
    R3D_NOTE_MEMORY_ODD = 2,    /* r3d_start() would refuse this layout */
    R3D_NOTE_NO_ANSWER = 4,     /* the chip is off, or this is not it */
    R3D_NOTE_PAGE_TABLES = 8,   /* r3d_draw_test() would refuse */
    R3D_NOTE_SCREEN_TILED = 16  /* the desktop is not stored line by line */
};

/* Fills values[R3D_SURVEY_ROWS]. If the chip does not answer, the first read
 * shows it and no other register is touched. Returns 1 if it answered. */
int r3d_survey_run(r3d_survey_read read, void *context, uint32_t *values);

unsigned r3d_survey_notes(const uint32_t *values);

/* Plug-detect signals 1 to 6. atom_ports.h tells which port each belongs to. */
enum r3d_plug { R3D_PLUG_UNKNOWN = 0, R3D_PLUG_EMPTY, R3D_PLUG_MONITOR };
enum r3d_plug r3d_survey_plug(const uint32_t *values, unsigned signal);

#endif
