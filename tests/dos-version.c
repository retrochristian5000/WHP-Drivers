/* Host-only tests: synthetic DOS INT 21h register values; no interrupts. */
#include "dos_version.h"
#include <stdio.h>

#define CHECK(test) do { ++checks; if (!(test)) { \
    fprintf(stderr, "DOS version test failure at line %d: %s\n", \
            __LINE__, #test); return 1; } } while (0)

int main(void)
{
    static const struct {
        unsigned int reported_major, reported_minor;
        int valid;
        unsigned int major, minor, oem;
        int carry;
        unsigned int ax;
        enum whp_dos_family_hint hint;
        enum whp_dos_api_profile profile;
    } samples[] = {
        /* A DR response wins over compatibility versions and OEM aliases. */
        { 7, 10, 1, 7, 10, 0x00u, 0, 0x1073u,
          WHP_DOS_HINT_DR_BDOS, WHP_DOS_PROFILE_OTHER },
        { 6, 22, 1, 6, 22, 0xffu, 0, 0x1067u,
          WHP_DOS_HINT_DR_BDOS, WHP_DOS_PROFILE_OTHER },
        { 7, 0, 1, 7, 0, 0x02u, 0, 0x1072u,
          WHP_DOS_HINT_DR_BDOS, WHP_DOS_PROFILE_OTHER },
        { 6, 0, 1, 6, 0, 0x00u, 0, 0x1072u,
          WHP_DOS_HINT_DR_BDOS, WHP_DOS_PROFILE_OTHER },
        { 5, 0, 0, 0, 0, 0x00u, 0, 0x1063u,
          WHP_DOS_HINT_DR_BDOS, WHP_DOS_PROFILE_UNVERIFIED },
        /* Carry rejects even a plausible BDOS value. SETVER may affect 3000h. */
        { 7, 10, 1, 7, 10, 0xffu, 1, 0x1073u,
          WHP_DOS_HINT_MS_OEM, WHP_DOS_PROFILE_710 },
        { 5, 0, 1, 6, 22, 0x02u, 1, 0x0001u,
          WHP_DOS_HINT_MS_OEM, WHP_DOS_PROFILE_622 },
        { 7, 0, 1, 7, 0, 0xffu, 1, 0x0001u,
          WHP_DOS_HINT_MS_OEM, WHP_DOS_PROFILE_700 },
        { 7, 10, 0, 0, 0, 0xffu, 1, 0x0001u,
          WHP_DOS_HINT_MS_OEM, WHP_DOS_PROFILE_UNVERIFIED },
        /* OEM-only and ambiguous results must suppress Microsoft profiles. */
        { 7, 10, 1, 7, 10, 0xeeu, 1, 0x0001u,
          WHP_DOS_HINT_DR_OEM, WHP_DOS_PROFILE_OTHER },
        { 7, 10, 1, 7, 10, 0xefu, 1, 0x0001u,
          WHP_DOS_HINT_DR_OEM, WHP_DOS_PROFILE_OTHER },
        { 7, 10, 1, 7, 10, 0xfdu, 1, 0x0001u,
          WHP_DOS_HINT_FREEDOS_OEM, WHP_DOS_PROFILE_OTHER },
        { 7, 10, 1, 7, 10, 0x00u, 1, 0x0001u,
          WHP_DOS_HINT_UNKNOWN, WHP_DOS_PROFILE_OTHER },
        /* Unchanged AX, bad BDOS IDs, wrong type, CP/Net and multiuser. */
        { 7, 10, 1, 7, 10, 0x99u, 0, 0x4452u,
          WHP_DOS_HINT_UNKNOWN, WHP_DOS_PROFILE_OTHER },
        { 7, 10, 1, 7, 10, 0x00u, 0, 0x1000u,
          WHP_DOS_HINT_UNKNOWN, WHP_DOS_PROFILE_OTHER },
        { 7, 10, 1, 7, 10, 0x00u, 0, 0x10ffu,
          WHP_DOS_HINT_UNKNOWN, WHP_DOS_PROFILE_OTHER },
        { 7, 10, 1, 7, 10, 0x00u, 0, 0x1173u,
          WHP_DOS_HINT_UNKNOWN, WHP_DOS_PROFILE_OTHER },
        { 7, 10, 1, 7, 10, 0x00u, 0, 0x1273u,
          WHP_DOS_HINT_DR_BDOS, WHP_DOS_PROFILE_OTHER },
        { 7, 10, 1, 7, 10, 0x00u, 0, 0x1473u,
          WHP_DOS_HINT_DR_BDOS, WHP_DOS_PROFILE_OTHER },
        { 7, 10, 1, 7, 10, 0x00u, 0, 0x1673u,
          WHP_DOS_HINT_DR_BDOS, WHP_DOS_PROFILE_OTHER },
    };
    size_t i;
    struct whp_dos_version v;
    int checks = 0;

    whp_dos_version_classify(6u, 22u, 1, 6u, 22u, &v);
    CHECK(v.profile == WHP_DOS_PROFILE_622 && v.true_known);
    CHECK(v.reported_major == 6u && v.true_minor == 22u);
    whp_dos_version_classify(7u, 0u, 1, 7u, 0u, &v);
    CHECK(v.profile == WHP_DOS_PROFILE_700);
    whp_dos_version_classify(7u, 10u, 1, 7u, 10u, &v);
    CHECK(v.profile == WHP_DOS_PROFILE_710);
    whp_dos_version_classify(5u, 0u, 1, 7u, 10u, &v);
    CHECK(v.profile == WHP_DOS_PROFILE_710 && v.reported_major == 5u);
    whp_dos_version_classify(7u, 10u, 0, 0u, 0u, &v);
    CHECK(v.profile == WHP_DOS_PROFILE_UNVERIFIED && !v.true_known);
    whp_dos_version_classify(7u, 10u, 1, 4u, 22u, &v);
    CHECK(v.profile == WHP_DOS_PROFILE_UNVERIFIED && !v.true_known);
    whp_dos_version_classify(7u, 10u, 1, 7u, 100u, &v);
    CHECK(v.profile == WHP_DOS_PROFILE_UNVERIFIED && !v.true_known);
    whp_dos_version_classify(6u, 20u, 1, 6u, 20u, &v);
    CHECK(v.profile == WHP_DOS_PROFILE_LEGACY);
    whp_dos_version_classify(8u, 0u, 1, 8u, 0u, &v);
    CHECK(v.profile == WHP_DOS_PROFILE_OTHER);
    whp_dos_version_classify(6u, 22u, 1, 6u, 22u, 0);
    for (i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
        enum whp_dos_family_hint hint;
        whp_dos_version_classify(samples[i].reported_major,
                                 samples[i].reported_minor, samples[i].valid,
                                 samples[i].major, samples[i].minor, &v);
        hint = whp_dos_version_refine(&v, samples[i].oem,
                                      samples[i].carry, samples[i].ax);
        if (hint != samples[i].hint || v.profile != samples[i].profile)
            fprintf(stderr, "Unexpected DOS family/profile in sample %zu\n", i);
        CHECK(hint == samples[i].hint && v.profile == samples[i].profile);
        CHECK(v.reported_major == samples[i].reported_major &&
              v.reported_minor == samples[i].reported_minor);
        CHECK(v.true_known == samples[i].valid &&
              v.true_major == samples[i].major && v.true_minor == samples[i].minor);
    }
    puts("DOS version and kernel family: synthetic checks passed");
    return checks < 9;
}
