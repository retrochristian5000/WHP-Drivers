#!/usr/bin/env python3
"""Cut the functions and tables the comparison tests need out of an unmodified
Linux drivers/gpu/drm/radeon folder. Prints C to stdout.

Linux 6.12 for the start-up, and with "ports" as a second argument for the
video port table. With "draw" as a second argument, Linux 3.10 for
the rectangle copy, which later versions no longer have."""
import re
import sys
from pathlib import Path

HEADERS = ["evergreend.h", "evergreen_reg.h", "radeon_ucode.h", "clearstate_defs.h",
           "clearstate_evergreen.h", "evergreen_blit_shaders.h"]
TABLES = {"evergreen.c": ["crtc_offsets", "supersumo_golden_registers",
                          "sumo_golden_registers",
                          "sumo_rlc_save_restore_register_list"]}
FUNCTIONS = {
    "radeon_device.c": ["radeon_program_register_sequence"],
    "rv515.c": ["rv515_vga_render_disable"],
    "rv770.c": ["r700_cp_stop"],
    "r600.c": ["r600_rlc_stop", "r600_disable_interrupts", "r600_enable_interrupts",
               "r600_ring_test"],
    "evergreen.c": ["evergreen_mc_wait_for_idle", "evergreen_mc_stop",
                    "evergreen_mc_resume", "evergreen_mc_program",
                    "evergreen_pcie_gart_tlb_flush", "evergreen_pcie_gart_enable",
                    "evergreen_gpu_init", "sumo_rlc_init", "evergreen_rlc_start",
                    "evergreen_rlc_resume", "evergreen_disable_interrupt_state",
                    "evergreen_cp_load_microcode", "evergreen_cp_start",
                    "evergreen_cp_resume"],
}

DRAW_HEADERS = ["evergreend.h", "radeon_blit_common.h"]
DRAW_TABLES = ["evergreen_default_state", "evergreen_vs", "evergreen_ps"]
DRAW_FUNCTIONS = {
    "evergreen_blit_kms.c": ["set_render_target", "cp_set_surface_sync", "set_shaders",
                             "set_vtx_resource", "set_tex_resource", "set_scissors",
                             "draw_auto", "set_default_state"],
    "r600_blit_kms.c": ["int2float", "r600_blit_create_rect", "r600_kms_blit_copy"],
}


def block(text: str, start: str, end: str, name: str) -> str:
    found = re.search(start + r".*?^" + re.escape(end) + r"$", text, re.M | re.S)
    if not found:
        raise SystemExit(f"not found in this Linux version: {name}")
    return found.group(0) + "\n"


def draw(folder: Path) -> int:
    for name in DRAW_HEADERS:
        print((folder / name).read_text())
    text = (folder / "evergreen_blit_shaders.c").read_text()
    for name in DRAW_TABLES:
        print(block(text, r"^const u32 " + name + r"\[", "};", name))
    for source, names in DRAW_FUNCTIONS.items():
        text = (folder / source).read_text()
        for name in names:
            print(block(text, r"^(?:static |__pure )?(?:void|unsigned|uint32_t)\s+" + name
                        + r"\([^;{]*\)\s*^\{", "}", name))
    return 0


def ports(folder: Path) -> int:
    print(block((folder / "atom.c").read_text(),
                r"^bool atom_parse_data_header\([^;{]*\)\s*^\{", "}", "atom_parse_data_header"))
    text = (folder / "radeon_atombios.c").read_text()
    print(block(text, r"^static const int object_connector_convert\[", "};", "convert"))
    for name in ("radeon_atombios_lookup_gpio", "radeon_atom_get_hpd_info_from_gpio",
                 "radeon_get_atom_connector_info_from_object_table"):
        print(block(text, r"^(?:static )?(?:struct )?\w+ " + name + r"\([^;{]*\)\s*^\{",
                    "}", name))
    return 0


def main() -> int:
    folder = Path(sys.argv[1])
    if sys.argv[2:] == ["draw"]:
        return draw(folder)
    if sys.argv[2:] == ["ports"]:
        return ports(folder)
    for name in HEADERS:
        text = (folder / name).read_text()
        print(re.sub(r'^#include "(?!clearstate_defs).*$', "", text, flags=re.M)
              .replace('#include "clearstate_defs.h"', ""))
    for source, names in TABLES.items():
        text = (folder / source).read_text()
        for name in names:
            print(block(text, r"^static const u32 " + name + r"\[", "};", name))
    for source, names in FUNCTIONS.items():
        text = (folder / source).read_text()
        for name in names:
            # A definition, not a declaration: no ';' before the opening brace.
            print(block(text, r"^(?:static )?(?:void|int|u32) " + name + r"\([^;{]*\)\s*^\{",
                        "}", name))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
