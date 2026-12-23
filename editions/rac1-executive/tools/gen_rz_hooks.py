#!/usr/bin/env python3
"""
The Randomizer's per-level entry points (src/rz_hooks.s).

tools/overlay_patch.py (feature randomizer) points every hooked call in a
level's code at a stub of that level, found by tools/gen_randomizer.py. A
stub passes the level to the C hook in the first argument register the
call itself leaves free, so the hook knows which program's copy of a game
function to call back (LVL in src/modseg.h). The output is kept as source;
run this after adding a hook kind, and add the kind to gen_randomizer.py's
patches() as well.

  python tools/gen_rz_hooks.py [-o src/rz_hooks.s]
"""
import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LEVELS = 19

HEADER = """/* Entry points for the Randomizer's hooks (src/randomizer_*.c), one per
 * level for each hooked call, so that the C hook knows which level program
 * made the call: tools/overlay_patch.py (feature randomizer) sends level L's
 * call sites to the stubs numbered L. Each passes L in the first free
 * argument register after the call's own arguments ($4-$7), and the moby
 * update loop's stub passes the update function the loop was about to call
 * ($3, the jalr's register) as well. Written by tools/gen_rz_hooks.py, kept
 * as source. Numeric register names: the SN assembler takes no aliases. */
.set noreorder
.text
"""

# The stub's name, its C hook, and its instructions; the last one sits in the jump's delay slot. {c} is the hook,
# {n} the level. The register is the first argument the hooked call leaves free: GiveItem(id, flag) takes $4 and
# $5, so its level goes in $6.
KINDS = [
    ("ee_rz_give_item", "ee_rz_give_item_c", ["j     {c}", "addiu $6, $0, {n}"]),
    ("ee_rz_item_banner", "ee_rz_item_banner_c", ["j     {c}", "addiu $6, $0, {n}"]),
    ("ee_rz_unlock_planet", "ee_rz_unlock_planet_c", ["j     {c}", "addiu $5, $0, {n}"]),
    ("ee_rz_planet_banner", "ee_rz_planet_banner_c", ["j     {c}", "addiu $5, $0, {n}"]),
    ("ee_rz_save", "ee_rz_save_c", ["j     {c}", "addiu $6, $0, {n}"]),
    ("ee_rz_gold_count", "ee_rz_gold_count_c", ["j     {c}", "addiu $4, $0, {n}"]),
    ("ee_rz_vendor_list", "ee_rz_vendor_list_c", ["j     {c}", "addiu $5, $0, {n}"]),
    ("ee_rz_slots_end", "ee_rz_slots_end_c", ["j     {c}", "addiu $4, $0, {n}"]),
    ("ee_rz_vendor_class", "ee_rz_vendor_class_c", ["j     {c}", "addiu $6, $0, {n}"]),
    ("ee_rz_health_draw", "ee_rz_health_draw_c", ["j     {c}", "addiu $5, $0, {n}"]),
    ("ee_rz_level_init", "ee_rz_level_init_c", ["j     {c}", "addiu $4, $0, {n}"]),
    ("ee_rz_place_mobys", "ee_rz_place_mobys_c", ["j     {c}", "addiu $7, $0, {n}"]),
    ("ee_rz_vendor_icon", "ee_rz_vendor_icon_c", ["j     {c}", "addiu $6, $0, {n}"]),
    ("ee_rz_vendor_text", "ee_rz_vendor_text_c", ["j     {c}", "addiu $5, $0, {n}"]),
    ("ee_rz_vendor_model", "ee_rz_vendor_model_c", ["j     {c}", "addiu $6, $0, {n}"]),
    ("ee_rz_vendor_place", "ee_rz_vendor_place_c", ["j     {c}", "addiu $5, $0, {n}"]),
    ("ee_rz_vendor_slogan", "ee_rz_vendor_slogan_c", ["j     {c}", "addiu $5, $0, {n}"]),
    ("ee_rz_vendor_holo", "ee_rz_vendor_holo_c", ["j     {c}", "addiu $5, $0, {n}"]),
    ("ee_rz_vendor_holo_add", "ee_rz_vendor_holo_add_c", ["j     {c}", "addiu $7, $0, {n}"]),
    ("ee_rz_vendor_fade", "ee_rz_vendor_fade_c", ["j     {c}", "addiu $5, $0, {n}"]),
    ("ee_rz_vendor_sound", "ee_rz_vendor_sound_c", ["j     {c}", "addiu $7, $0, {n}"]),
    # Mission_UpdateObjectives() takes no argument
    ("ee_rz_mission_update", "ee_rz_mission_update_c", ["j     {c}", "addiu $4, $0, {n}"]),
    ("ee_rz_map_icon", "ee_rz_map_icon_c", ["j     {c}", "addiu $6, $0, {n}"]),
    # update_hero_hoverboard_race_progress() takes no argument
    ("ee_rz_race_progress", "ee_rz_race_progress_c", ["j     {c}", "addiu $4, $0, {n}"]),
    # the moby update loop's jalr $3: the moby is in $4; the update function becomes the hook's second argument
    ("ee_rz_moby_update", "ee_rz_moby_update_c", ["addiu $6, $0, {n}", "j     {c}", "addu  $5, $3, $0"]),
    # the pause menu's name box draw: not a patched call but a widget's draw pointer, which src/goodies.c sets
    # from the table below when the pause menu opens in a level
    ("ee_rz_name_draw", "ee_rz_pause_name_c", ["j     {c}", "addiu $5, $0, {n}"]),
    # the pause menu's front page's first row's draw, the same way
    ("ee_rz_pause_row_draw", "ee_rz_pause_row_c", ["j     {c}", "addiu $5, $0, {n}"]),
]
# kinds whose 19 stubs are also listed in a word table, for a data patch
TABLES = ["ee_rz_name_draw", "ee_rz_pause_row_draw"]


def stubs() -> str:
    out = [HEADER]
    for name, hook, instructions in KINDS:
        out.append(f".extern {hook}\n")
        for level in range(LEVELS):
            out.append(f".globl {name}_{level:02d}\n{name}_{level:02d}:\n")
            for instruction in instructions:
                out.append("    " + instruction.format(c=hook, n=level) + "\n")
    for name in TABLES:
        out.append(f".align 2\n.globl {name}_table\n{name}_table:\n")
        for level in range(LEVELS):
            out.append(f"    .word {name}_{level:02d}\n")
    return "".join(out)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0].strip())
    ap.add_argument("-o", "--output", type=Path, default=ROOT / "src/rz_hooks.s")
    args = ap.parse_args()
    args.output.write_text(stubs(), newline="\r\n")
    print(f"wrote {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
