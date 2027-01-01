#include "dos_version.h"

void whp_dos_version_classify(unsigned int reported_major,
                              unsigned int reported_minor,
                              int true_result_valid,
                              unsigned int true_major,
                              unsigned int true_minor,
                              struct whp_dos_version *out)
{
    if (out == 0)
        return;
    out->reported_major = (unsigned char)reported_major;
    out->reported_minor = (unsigned char)reported_minor;
    out->true_major = 0;
    out->true_minor = 0;
    out->true_known = 0;
    out->profile = WHP_DOS_PROFILE_UNVERIFIED;

    /* The int 21h/3306h contract applies to DOS 5+. Validate the caller's
     * sampled registers; no reported-version fallback authorizes APIs.
     */
    if (!true_result_valid || true_major < 5u || true_major > 99u ||
        true_minor >= 100u)
        return;

    out->true_major = (unsigned char)true_major;
    out->true_minor = (unsigned char)true_minor;
    out->true_known = 1;
    if (true_major == 6u && true_minor == 22u)
        out->profile = WHP_DOS_PROFILE_622;
    else if (true_major == 7u && true_minor == 0u)
        out->profile = WHP_DOS_PROFILE_700;
    else if (true_major == 7u && true_minor == 10u)
        out->profile = WHP_DOS_PROFILE_710;
    else if (true_major < 7u)
        out->profile = WHP_DOS_PROFILE_LEGACY;
    else
        out->profile = WHP_DOS_PROFILE_OTHER;
}

enum whp_dos_family_hint whp_dos_version_refine(struct whp_dos_version *out,
                                                unsigned int oem,
                                                int dr_carry,
                                                unsigned int dr_ax)
{
    /* RBIL tables 01580/01581: mask CP/Net in AH, check AL separately.
     * Recognize the DR DOS 3.41+ BDOS range, including SETVER aliases.
     */
    unsigned int type = (dr_ax >> 8) & ~0x02u;
    unsigned int bdos = dr_ax & 0xffu;
    int dr = !dr_carry && (type == 0x10u || type == 0x14u) &&
             bdos >= 0x63u && bdos <= 0x7fu;

    /* A positive DR query overrides even a Microsoft-like OEM byte.
     * 00h is shared by IBM and several DR derivatives (RBIL 01394).
     */
    if (!dr && (oem == 0x02u || oem == 0xffu))
        return WHP_DOS_HINT_MS_OEM;

    if (out != 0 && out->true_known)
        out->profile = WHP_DOS_PROFILE_OTHER;
    if (dr)
        return WHP_DOS_HINT_DR_BDOS;
    if (oem == 0xeeu || oem == 0xefu)
        return WHP_DOS_HINT_DR_OEM;
    if (oem == 0xfdu)
        return WHP_DOS_HINT_FREEDOS_OEM;
    return WHP_DOS_HINT_UNKNOWN;
}
