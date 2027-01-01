#include "r3d_survey.h"

#define ALL_ONES 0xFFFFFFFFuL

/* Offsets from Linux 6.12: evergreend.h, and evergreen_reg.h for the screens. */
const struct r3d_survey_row r3d_survey[R3D_SURVEY_ROWS] = {
    {0x98F4uL, "CC_RB_BACKEND_DISABLE", "Is the first render back end working?"},
    {0x5428uL, "CONFIG_MEMSIZE", "How much video memory is there?"},
    {0x86D8uL, "CP_ME_CNTL", "Is the command engine stopped?"},
    {0x6E70uL, "1:CRTC_CONTROL", "Is screen 1 sending a signal?"},
    {0x7A70uL, "2:CRTC_CONTROL", "Is screen 2 sending a signal?"},
    {0x6024uL, "DC_HPD1_CONTROL", "Is plug-detect 1 switched on?"},
    {0x601CuL, "DC_HPD1_INT_STATUS", "Is a monitor on plug-detect 1?"},
    {0x6030uL, "DC_HPD2_CONTROL", "Is plug-detect 2 switched on?"},
    {0x6028uL, "DC_HPD2_INT_STATUS", "Is a monitor on plug-detect 2?"},
    {0x603CuL, "DC_HPD3_CONTROL", "Is plug-detect 3 switched on?"},
    {0x6034uL, "DC_HPD3_INT_STATUS", "Is a monitor on plug-detect 3?"},
    {0x6048uL, "DC_HPD4_CONTROL", "Is plug-detect 4 switched on?"},
    {0x6040uL, "DC_HPD4_INT_STATUS", "Is a monitor on plug-detect 4?"},
    {0x6054uL, "DC_HPD5_CONTROL", "Is plug-detect 5 switched on?"},
    {0x604CuL, "DC_HPD5_INT_STATUS", "Is a monitor on plug-detect 5?"},
    {0x6060uL, "DC_HPD6_CONTROL", "Is plug-detect 6 switched on?"},
    {0x6058uL, "DC_HPD6_INT_STATUS", "Is a monitor on plug-detect 6?"},
    {0x265CuL, "FUS_MC_VM_MD_L1_TLB0_CNTL", "How are addresses translated?"},
    {0x2660uL, "FUS_MC_VM_MD_L1_TLB1_CNTL", "How are addresses translated?"},
    {0x2664uL, "FUS_MC_VM_MD_L1_TLB2_CNTL", "How are addresses translated?"},
    {0x98F8uL, "GB_ADDR_CONFIG", "Which tiling did the BIOS set?"},
    {0x8010uL, "GRBM_STATUS", "Is the drawing engine idle?"},
    {0x6804uL, "1:GRPH_CONTROL", "How is screen 1 stored?"},
    {0x7404uL, "2:GRPH_CONTROL", "How is screen 2 stored?"},
    {0x6800uL, "1:GRPH_ENABLE", "Is screen 1 on?"},
    {0x7400uL, "2:GRPH_ENABLE", "Is screen 2 on?"},
    {0x6818uL, "1:GRPH_PITCH", "How long is a line of screen 1?"},
    {0x7418uL, "2:GRPH_PITCH", "How long is a line of screen 2?"},
    {0x6810uL, "1:GRPH_PRIMARY_SURFACE_ADDRESS", "Where is screen 1?"},
    {0x7410uL, "2:GRPH_PRIMARY_SURFACE_ADDRESS", "Where is screen 2?"},
    {0x681CuL, "1:GRPH_PRIMARY_SURFACE_ADDRESS_HIGH", "Upper part of it"},
    {0x741CuL, "2:GRPH_PRIMARY_SURFACE_ADDRESS_HIGH", "Upper part of it"},
    {0x2024uL, "MC_VM_FB_LOCATION", "Where does the chip see video memory?"},
    {0x203CuL, "MC_VM_SYSTEM_APERTURE_DEFAULT_ADDR", "Can the engine reach it all?"},
    {0x2038uL, "MC_VM_SYSTEM_APERTURE_HIGH_ADDR", "Can the engine reach it all?"},
    {0x2034uL, "MC_VM_SYSTEM_APERTURE_LOW_ADDR", "Can the engine reach it all?"},
    {0x3F00uL, "RLC_CNTL", "Did the BIOS start the power controller?"},
    {0x0E50uL, "SRBM_STATUS", "Is the rest of the chip idle?"},
    {0x1410uL, "VM_CONTEXT0_CNTL", "Are page tables off?"}
};

static uint32_t value_of(const uint32_t *values, uint32_t reg)
{
    int i;
    for (i = 0; i < R3D_SURVEY_ROWS; ++i)
        if (r3d_survey[i].reg == reg) return values[i];
    return ALL_ONES;
}

int r3d_survey_run(r3d_survey_read read, void *context, uint32_t *values)
{
    int i, answers = read(context, 0x8010uL) != ALL_ONES;
    for (i = 0; i < R3D_SURVEY_ROWS; ++i)
        values[i] = answers ? read(context, r3d_survey[i].reg) : ALL_ONES;
    return answers;
}

static int tiled(const uint32_t *values, uint32_t screen)
{
    return (value_of(values, 0x6800uL + screen) & 1) &&
           ((value_of(values, 0x6804uL + screen) >> 20) & 7) > 1;
}

/* As evergreen_hpd_sense(); the answer counts only while the signal is on. */
enum r3d_plug r3d_survey_plug(const uint32_t *values, unsigned signal)
{
    uint32_t step = 12uL * (signal - 1);
    if (signal < 1 || signal > 6 || value_of(values, 0x6024uL + step) == ALL_ONES ||
        !(value_of(values, 0x6024uL + step) >> 28 & 1))
        return R3D_PLUG_UNKNOWN;
    return value_of(values, 0x601CuL + step) & 2 ? R3D_PLUG_MONITOR : R3D_PLUG_EMPTY;
}

unsigned r3d_survey_notes(const uint32_t *values)
{
    uint32_t size = value_of(values, 0x5428uL);
    uint32_t location = value_of(values, 0x2024uL);
    uint32_t base = location & 0xFFFF, top = location >> 16;
    unsigned notes = 0;
    if (value_of(values, 0x8010uL) == ALL_ONES || size == ALL_ONES ||
        location == ALL_ONES)
        return R3D_NOTE_NO_ANSWER;
    if (value_of(values, 0x8010uL) >> 31) notes |= R3D_NOTE_BUSY;
    if (!size || top < base || ((size - 1) >> 24) > top - base)
        notes |= R3D_NOTE_MEMORY_ODD; /* the same rule as r3d_start() */
    if (value_of(values, 0x1410uL) & 1) notes |= R3D_NOTE_PAGE_TABLES;
    if (tiled(values, 0) || tiled(values, 0xC00uL)) notes |= R3D_NOTE_SCREEN_TILED;
    return notes;
}
