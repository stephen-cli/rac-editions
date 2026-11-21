/* The effect pool's size, as large as each level's memory allows.
 *
 * The game's effect records (sparks, debris, glows, and the Pyrocitor's
 * flame, whose records are also what its damage is collected from:
 * update_pyrocitor_flame_effect_slots) come from create_part2
 * (func_L00_00268760), which hands out the next free record below a
 * limit, 0x800 in retail, and returns 0 at the limit: an effect asked for
 * while the pool is full is simply not made. The pool is the level's last
 * allocation and runs up toward the stack at the top of RAM, and the
 * Charge Boots class in every level's core moves it up by the core's
 * growth, so tools/overlay_patch.py (effect_pool) writes a limit of 0x400
 * into every level program: on Blarg Station a full retail pool reached
 * the stack (docs/FEATURES.md, the explosion freeze). On most levels
 * several hundred KB lie free above 0x400 records. There a limit of 0x400 was the Pyrocitor's cut-out: its flame
 * takes a few hundred records of its own, and where a place keeps many
 * effects alive the pool filled and the flame stopped while the button
 * was held.
 *
 * So once a level has placed its pool (the word the allocator reads its
 * start from, tools/gen_randomizer.py ee_rz_effect_pool), the limit in
 * that level program's code becomes the most records that end STACK_ROOM
 * (src/modseg.h: the stack and the unused heap) below the top of RAM, up to retail's 0x800 and never below the 0x400
 * written on the disc. The new level's program comes from the disc with
 * 0x400 again. The instructions are written once per level load, and the
 * data cache written back and the instruction cache cleared after. The RAM
 * above the pool's new end is what the Randomizer's gadget models use
 * (src/randomizer_world.c), which asks here for the limit; the pool first
 * leaves out the room the level's stand-ins need (ee_rz_model_room), never
 * going below 0x400 for it. On Blarg Station on a return, with its finished
 * missions' mobys left out, a full pool would leave 83 KB, and the pool
 * ends lower so that the largest models (91 KB) fit too; on a first visit nothing fits above 0x400. */
#include "modseg.h"

DECLARE_LVL(create_part2);
extern const u32 ee_rz_effect_pool[19];   /* tools/gen_randomizer.py: the word holding the pool's start */
extern void flush_cache(s32);             /* FlushCache: 0 writes the data cache back, 2 clears the instruction cache */

#define LEVELS          19
#define RECORD_SIZE     0x40
#define RETAIL_RECORDS  0x800
#define DISC_RECORDS    0x400               /* tools/overlay_patch.py EFFECT_RECORDS: a level program as loaded */
#define WRAP_SITE       0x10                /* addi $1, $24, -N: the limit test */
#define SPARE_SITE      0x2C                /* addi $6, $0, N: a search retail never reaches */
#define SCAN_SITE       0x9C                /* addi $10, $24, -N: the next free record's search */
#define ADDI_WRAP       0x23010000u
#define ADDI_SPARE      0x20060000u
#define ADDI_SCAN       0x230A0000u

static volatile u32 *site(s32 L, u32 offset)
{
    return (volatile u32 *)(LVL(L, create_part2, u8 *) + offset);
}

s32 ee_effect_pool(s32 L)
{
    u32 base, room, models, records;
    s32 limit;
    if (L < 0 || L >= LEVELS || (*site(L, WRAP_SITE) & 0xFFFF0000u) != ADDI_WRAP) {
        return 0;
    }
    limit = -(s16)(*site(L, WRAP_SITE) & 0xFFFF);
    base = *(volatile u32 *)ee_rz_effect_pool[L];
    if (limit != DISC_RECORDS || base == 0 || base >= RAM_END - STACK_ROOM) {
        return limit;                       /* raised already this load, or no pool placed yet */
    }
    room = RAM_END - STACK_ROOM - base;
    models = ee_rz_model_room(L);
    if (models >= room) {
        return limit;
    }
    records = ((room - models) / RECORD_SIZE) & ~7u;   /* whole bytes of the allocator's bitmap */
    if (records > RETAIL_RECORDS) {
        records = RETAIL_RECORDS;
    }
    if ((s32)records <= limit) {
        return limit;
    }
    *site(L, WRAP_SITE) = ADDI_WRAP | (-records & 0xFFFF);
    *site(L, SPARE_SITE) = ADDI_SPARE | records;
    *site(L, SCAN_SITE) = ADDI_SCAN | (-records & 0xFFFF);
    flush_cache(0);
    flush_cache(2);
    return records;
}
