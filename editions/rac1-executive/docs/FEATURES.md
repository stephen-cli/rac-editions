# Features and how each is implemented

Addresses are PAL (SCES_509.16) unless marked. Level-code functions are
named as in OpenRAC's catalogue (`func_LNN_XXXXXXXX`: level NN's copy at
address X; the shared code sits at a different address in every level and
`tools/overlay_patch.py` resolves each per level).

## How code changes reach the game

The boot executable's own gameplay text (from 0x15F000) is replaced by every
level program, so gameplay code is patched in the level programs, which are
stored raw on the disc inside each level's data range. For now a feature is a
set of word patches plus, when more than a word is needed, a shim placed in a
**code cave**: one of the linker remnants OpenRAC catalogues
(`config/overlays/linker_remnants.txt`), dead words retail's linker left of
stripped functions. `func_L00_001F3DF0` is a 44-byte remnant present in all
19 levels and is the first cave in use (24 of its 44 bytes taken).

Resident game state the shims read is in the executable's core and never
moves: the save's global chunks live at 0x13D388.. and 0x15ED84.. (ReRAC's
`docs/plan/game_state.md`, US addresses; this block is +0x100 on PAL).

Limits of word patches: a patched function cannot grow and the remnants
hold only a few words. Code of any size goes in the **mod segment**
(below). The wrench repack route does not carry these patches yet (they
would have to be applied to the unpacked overlay ELFs in the mod bank); use
the in-place image.

## The mod segment (resident code in C)

`tools/modseg.py` compiles `src/*.c` with the game's own compiler (SN GCC
2.95.3, `-O2 -G0`), links it at **0x00096000** against the game's symbols,
and writes a flat image that OpenRAC's `tools/boot_elf.py --segment` carries
in the boot executable as a second loadable segment. The console's ELF
loader places it in RAM at boot; level programs replace memory from 0x15F000
up and never touch it. The executable grows past its retail size, so
`tools/install.py` (common/iso_image.py) writes it in new sectors at the end
of the image and moves the directory record (verified booting in PCSX2 from
sector 2058000).

- Only the resident core, below 0x15F000 (core text, data, bss, lit), is at
  one address: `D_XXXXXXXX` there can be used directly (bolts, current
  level, completes, the save's flags...). Everything above it, the
  executable's own game text and data included, is re-linked into every
  level program at level-specific addresses (the catalogue's "exe" kind
  lists 19 places too: `func_001FFCB0` is at 0x236298 in Veldin, 0x24B8A8
  in Novalis). So any function above the core is reached through
  `DECLARE_LVL(name)` / `LVL(level, name, type)`, a 19-entry table the build
  emits from the catalogue, indexed by the **running level**; and
  level-local data through `LVL_DATA(level, name, type)`, a table the build
  reads from the disc (`tools/modseg.py` `LEVEL_DATA`: a function and the
  offsets of a lui/addiu pair that addresses it). The build refuses a direct
  reference above 0x15F000.
- **The running level is not the game's current-level variable**
  (`D_0015EE84`). Loading a save from the pause menu writes the save's
  globals, that variable included, while the old level program still runs
  its last frames; hooks that indexed the tables with it then called the new
  level's addresses inside the old program (R5900 "jump to unaligned
  address" on every second load, owner 2026-10-17; the first load, from the
  frontend, has no hooks running). Since then a hook learns its level from
  its own call site: `src/hooks.s` trampolines (the `jal` targets) pass the
  return address to the C hook, and `ee_level_of_call` (src/level.c)
  matches it against the hooked function's 19 addresses plus the site's
  offset (`EE_SITE_*` in src/modseg.h, which `tools/overlay_patch.py` reads
  too). msg_string's entry patch, a plain `j`, gets `addiu $at, $zero,
  LEVEL` in its delay slot instead, read by `src/text_hook.s`.
- Exported functions (`modseg.sym`) are hook targets for
  `tools/overlay_patch.py`: redirect a call site in level code with `jal`.
- Region, confirmed 2026-10-17 on a PCSX2 savestate taken in Batalia
  (tools/ramscan.py): 0x84000-0x95560 holds the PS2 kernel's ELF loader
  (left over from boot, never touched by the game), 0x95561-0x10007F is all
  zero, and the disassembly references nothing in 0x80000-0xFFFFF. So the
  segment had 0xA0000-0xFFFFF (384 KB). In practice a segment ending at
  0xF2580 once left the title screen deaf to the pad in PCSX2, while ends of
  0xF2380 and below worked; the base moved down to 0x9E000 on 2026-10-25 (a
  build there had already run on the owner's PS3), and the end was held at
  0xF2380. A canary build (2026-10-27) filled the segment's tail to 0xFC000
  with a pattern and read the whole region back over PINE at boot, on the
  title screen, in a level, after a save and after quitting to the title:
  nothing but the segment's own variables changed, and the title took the
  pad. The same image on the PS3 (2026-10-30) took the pad on the title,
  loaded saves on Metropolis, Umbris and Hoven, saved over a slot, quit to
  the title and loaded the save again, playing on through each step; the
  PS3 has no way to read memory back, so the first real build whose segment
  ends past 0xF2380 is the PS3's check that nothing there writes into it.
  So SEGMENT_END_LIMIT is now 0xFC000, and
  0x95564-0x9E000 (the ELF loader ends at 0x95560) stayed zero throughout.
  The base moved down into that room, to 0x96000, on 2026-12-22, when the
  segment had filled to 0x40 bytes under its end limit: 0x8000 bytes more.
  A build at this base boots, loads a save and plays in PCSX2 (a card save
  was not made); the PS3 has not run one yet. The game's level-load staging buffer
  is at 0xFE0000 (whole level data range), the frontend's near 0x1FF7FF0;
  both in the upper half of RAM.
- The mod segment is the default route; the cave shim of x4 remains as
  feature `metal_detector_10x` for reference.

## Bolt drops: the anti-farm limiter's 301-351 band pays its fraction (2026-10-27) — fixed; patch checked against all 19 levels, not yet seen in play

**What was wrong.** R&C1 judges the bolts a respawned enemy drops (one whose
mission is done) by an anti-farm limiter in the bolt drop,
func_L00_00261B00: from the save's rate m of such bolts a minute of active
play, under 91 it pays x5, up to 149 x4 to x2, 150-300 x1, from 352 a tenth,
and from 301 to 351 it means to pay amount x (360 - m) / 80, a factor from
0.74 at 301 down to 0.1 at 352 that meets the tiers on both sides. Retail
computes `(360 - m) / 80` in integers before multiplying, which is 0 across
the whole band, and the drop's minimum makes it 1: every drop in that band
paid 1 bolt, less than the tenth paid by farming faster.

**What changed (feature `limiter_fade`, on in every build).** The six words
at +0x308 multiply first, `amount x (360 - m)`, then divide by 80, as Going
Commando's copy of this code does; the divide-by-zero trap the compiler put
after the constant divisor goes. The bonus band's whole-number steps (x4,
x3, x2) stay: they are retail's own, and its debug print shows the factor
as a whole number. The function is the same code in all 19 levels, so the
offsets are too; tools/overlay_patch.py checks each retail word before
writing.

## x1: the Challenge Mode bolt multiplier, "skill" economy (2026-10-27) — working in PCSX2, awaiting owner test

**What it does.** In Challenge Mode a kill pays a multiplier that climbs
while Ratchet is not hit, each step costing more kills than the last, as in
Going Commando: a step from xm costs 2m^2 + 2 kills, so x2 after 4 kills, x3
after 14, x4 after 34 and x5 after 68. Any hit drops it back to x1. An enemy
that has died before pays a falling share of the bonus, by its saved death
count. The bolt counter shows the multiplier in orange below its bolt icon
while it is above x1, as Going Commando does, and pops up on each step.
Challenge Mode no longer doubles every drop: it pays what a first
playthrough pays, and the multiplier is the way to earn more. This is the
"skill" economy, the default; `tools/install.py --economy classic` builds
retail's instead (the doubling and retail's limiter; the limiter's 301-351
fix and the Metal Detector's 10x are in both).

**Going Commando's version (Oozla's program on the USA disc).**
- The multiplier byte (PlayerStats + 0x3A) climbs in 0x30F7A8: on a kill of
  one of 64 enemy kinds, outside battle events, while below x20, a kill
  counter goes up, and when it reaches half the multiplier (rounded up) the
  multiplier steps up, so x20 takes 100 kills. The hero-hit routine sets it
  back to 1 whenever a hit does damage (0x2B3858); starting Challenge Mode
  sets it to 1 (0x34E1D0). A step plays a sound (0x30F89C).
- The death payout (0x30F920) scales a kill's bolts by the enemy's earlier
  deaths (0x2D9528: a 3-bit count per placed enemy, nibbles at 0x19B4A8 +
  level x 0x400 indexed by uid, incremented at each death and saturating at
  7; the share 100, 50, 40, 30, 25, 20, 15, 10 % from 0x1A89C8, or always
  100 % for a flagged enemy from 0x1A89D0), then multiplies by the
  multiplier as it was before that kill's step, for creatures only, and the
  anti-farm limiter judges the multiplied drop.
- It keeps retail's Challenge Mode doubling in the bolt drop, and it scales
  each planet's enemies' health and damage in Challenge Mode (three floats
  per level at 0x2635C8: Oozla x12 health, x20 damage; Yeedil x2.4 and
  x4.5), which R&C1 has nothing like.

**Why R&C1's is tuned differently.** R&C1's enemies die faster and hit less
often, and its Challenge Mode spending is fixed: 150,000 bolts for the RYNO
and 250,000 for the ten Gold Weapons. Placed bolt values over the 19 levels
(gameplay instances, one pass) are 75,502 in crates and 46,600 in 1,727
enemies; retail Challenge Mode doubles that to ~244,000, which matches a
complete Challenge Mode run's pickups (242,487 on a 100% save). With the
doubling gone, the Metal Detector at 10x (174,600) and crates at x1, a run
earns ~297,000 at x1; modelled with hits at random, ~353,000 for a player
hit every 15 kills (1 % of kills at x5), ~414,000 every 60 kills (28 % at
x5), ~463,000 every 300 (76 % at x5). Going Commando's x20 on top of the
doubling would make a run worth over a million. The x1 floor is deliberate:
a player hit often who skips the Metal Detector earns less than retail.

**How R&C1 pays a kill.** SetDeathBits (func_L00_002584A8) spreads the
moby's placed bolt value +-25 % and calls the bolt drop,
func_L00_00261B00(moby, low, high, flags, path): it picks the amount,
doubled in Challenge Mode, runs the anti-farm limiter on it and throws the
bolts as 50/20/5/1-bolt pieces through SpawnBolt (func_L00_002A86D8). R&C1's
base already falls for a repeat: the level loader halves a placed enemy's
value once it has died before, and a respawn after its mission pays its
lower post-mission value. The limiter judges drops under 500 from mobys
whose mission is complete (D_L00_0015FD48[mission] == 0xFF: respawns), by
the rate m = such bolts per minute of active play, saved in D_0015EF28
(frames, counted while a pad input came within 15 s) and D_0015EF2C (bolts,
from pieces SpawnBolt was told came from such a drop). Under 91 a minute it
pays x5, up to 149 x4 to x2, 150-300 x1, 301-351 a fading fraction (feature
`limiter_fade`), from 352 a tenth. Retail halves m in Challenge Mode to
cancel the doubling.

**Spawners.** R&C1's spawners (Gemlik's class 1885, Aridia's sand shark
nests, Batalia's bomber tanks, one Kerwan helicopter; the only placements
with flag 0x10, which the per-source bolt tally D_0014D690 tracks) recycle
a small pool of placed enemies, each with its own uid (Gemlik: four
robosquawkers per spawner, listed in its pvars), so a per-uid death count
counts their kills like any other's. The spawner itself is a destroyable
enemy (166 bolts on Gemlik).

**The changes (feature `bolt_multiplier`, src/bolt_multiplier.c).**
- In the bolt drop, the same code in every level: the doubling (+0x15C,
  `sll`) and the halving (+0x1F4, `sra`) become `nop`, together, so the
  limiter judges Challenge Mode's rate as it judges a first playthrough's.
- SetDeathBits's call of the drop (+0x32C, EE_SITE_DEATH_DROP) goes to
  `ee_bolt_drop`. In Challenge Mode (the completion count above 0, or
  D_0015EFA0), a creature's kill (class type 5 at class + 0x46): the enemy's
  death count goes up; then, outside the excluded sections, the base drops
  through retail as before (the limiter sees and counts it), and the bonus,
  base x (multiplier - 1) x Going Commando's share for the enemy's earlier
  deaths, drops as its own pieces with flag 0x20, which keeps it out of the
  limiter; the kill then counts towards the next step. The falloff scales
  the bonus, not the base, because R&C1's base already falls on a repeat.
  For a respawn, the bonus takes the limiter's penalty tiers but never its
  slow-play bonus (R&C1's limiter sits in that tier most of the time, and
  it would stack on the multiplier), and the bonus counts towards the
  limiter's rate, as Going Commando's multiplied drops do.
- Excluded sections neither pay, climb nor reset the multiplier: the hero
  in state 0x32 (the hero driven by something else: Pokitaru's ship code
  tests it, Batalia's cannon and Gaspar's mountable turret set it, scripted
  moments use it, and HudBoltsDraw hides the bolt counter in it) or in
  vehicle mode 2 or 3 (hero + 0x20A4: Giant Clank, and the vehicle mode of
  the turret-style hero states 0x53-0x59 and 0x65-0x67).
- The death counts: a nibble per enemy in the save's twentieth page
  (EE_DEATHS_PAGE, src/modseg.h: 0x200-0x6FF of the page no level owns).
  `tools/gen_enemy_ids.py` reads each level's gameplay file and moby class
  table from the disc and lists its bolt-paying creatures by uid (2,279 over
  the 19 levels, 25 on Veldin to 207 on Blarg Station), and a kill finds its
  slot by binary search in its level's list. A full save writes the page; so
  that every kill does not write to the card, the counts follow the game's
  own autosaves: the memcard_Save wrapper (`ee_rz_save_c`, every call in
  level code) marks the page due, and `ee_page19_autosave` writes it on the
  next gameplay frame. A new game and the Challenge Mode reset restore the
  page from the disc's new-game state, so the counts restart with each run.
- The reset: once a frame, from the HUD update hook, the hero's hit points
  (hero + 0x22A8) going down while the vehicle mode stays the same (entering
  and leaving Clank swaps the hit points) and outside excluded sections in
  both frames sets it back to x1; a level change (loading a save passes
  through the title) starts the comparison afresh.
- The multiplier is saved, as Going Commando saves its own: it and the
  kills since its last step are two bytes in the same page (0x700), written
  the way the death counts are, so loading a save brings back the
  multiplier and the progress towards the next step it was saved with. A
  new game and the Challenge Mode reset start at x1; saves without the
  bytes load at x1.
- The HUD: the bolt counter's slot draws HudBoltsDraw (func_L00_0023A788);
  each frame the HUD update swaps the slot's draw for the edition's, which
  draws retail's counter and then "x2"-"x5" in orange, right-aligned under
  the bolt icon, fading with the counter's text (D_L00_0015F908, read at
  gp - 0x73F8 as HudBoltsDraw reads it). Re-queuing the counter compares the
  pending callbacks, not the active one, so the swap survives every pickup.
  A step queues the counter as CollectBolt does (queue_animation_update(2,
  0x754E, HudBoltsInit, HudBoltsUpdate, HudBoltsDraw, &gBolts, 9999999)), so
  it shows. No sound: Going Commando's step sound goes unheard under the
  gunfire.
- The level's mission states come from `tools/modseg.py` LEVEL_DATA
  `mission_state` (the drop's lui/addiu at +0xA4/+0xA8).

**Tested in PCSX2.** On Novalis in a Challenge Mode save: x2 on the fourth
kill without a hit, the counter popping up with "x2"; an enemy's hit back
to x1; each kill adding one to the enemy's death count, respawned enemies'
counts reaching 2; a full save carrying the counts to the card, and after
further kills the ship's autosave on the flight to Kerwan writing the page
again (the card's counts equal to RAM's). From the first build: a kill at
x3 paid above the enemy's x1 range, crates leave the multiplier alone, and
a normal save pays kills as retail with nothing shown. Not yet tried: an
excluded section (a turret, a ship, Giant Clank), the bonus's exact falloff
amounts, a classic build in play, the PS3.

## x4: Metal Detector gives 10x bolts in challenge mode, 20x in a Randomizer save — 10x owner-confirmed 2026-10-17; 20x 2026-10-18; back to 10x in challenge mode with x1 (2026-10-27), awaiting owner test

**2026-10-27, with the bolt multiplier (x1).** Challenge Mode's stashes pay
10x again (one circlenut a step, 174,600 a run): with retail's doubling gone
and the multiplier paying on kills, 20x made a run worth ~590,000 against
400,000 of spending. The stashes ignore the multiplier, so a hit never makes
digging worth less. A Randomizer save keeps 20x (349,200): it needs the
RYNO, its vendor checks and the five Gold Weapons sold outside Challenge
Mode (4 Gold Bolts each plus their bolt price) from a first playthrough's
income, with few planets open early on. The entry below describes 20x as
it was built.

**Randomizer saves (owner, 2026-10-24).** The 20x applies in a Randomizer
save too (`ee_rz_active()`, src/randomizer_save.c: the record is in
memory), though it is no challenge-mode run: the shuffled items leave the
RYNO and the Gold Weapons to buy with bolts found along the way, and the
spots are the grind the owner wants for it. Retail saves outside Challenge
Mode pay as before.

**Goal (owner, 2026-10-18).** Make a Challenge Mode run that collects every
hidden spot a better way to the 400,000 bolts of the RYNO (150,000) and the
ten Gold Weapons (250,000 together) than the Blackwater City crate farm
(forum figures 58,000-100,000 bolts an hour, so 4-7 hours for 400,000).

**The spots.** 358 spots of class 605 over 18 levels (none in the Veldin
tutorial), 17,460 bolts in retail: 347 hold 50, 11 hold 10 (ten on
Kalebo III, one on Veldin 2). Counted from the unpacked gameplay instances
(`OpenRAC/assets/wrench/rac1-pal`). Each spot's pvars `+0x10`/`+0x14` are a
path and a volume (-1 for none) that the hero must be inside for the spot to
register (`func_L01_002F4290`), not a mission lock. At 10x the run pays
174,600; at 20x 349,200, the rest of the 400,000 coming from the run's
enemies and crates (not measured).

**Not farmable.** Each 5-bolt step taken from a spot is counted in a nibble
of the table at `0x14C010` (16 bytes per level, one nibble per spot in
placement order; `func_L00_002D42D8` increments it), which is a per-level
save block (id 3008, 0x10 bytes, saved for all 20 level slots). The spot's
init subtracts it from the count, so a drained spot stays drained for the
run. The challenge-mode reset `func_00227DB0` keeps 0x50 bytes at
`0x14BFC0`, which ends exactly at `0x14C010`, and restores everything else
from the new-game save, so the spots refill once per challenge-mode run.

**Mechanism in retail.** Hidden bolt spots are mobys of class 605 (wrench
underlay: "Metal Detector", the placed spot; class 585 is the held gadget's
own moby). The held detector's update function `func_L00_002D4398`
(class 585) tracks the nearest spot (`hero + 0x2040`), and when within 1.0
drains the spot's bolt count (`spot->pvars + 0x18`) in steps of 5, the whole
spot in one frame, each step
spawning one bolt through `func_L00_002A86D8(spot, pos, dir, 0x13, value=5, 0)`.
That spawner maps the value to a bolt class: 5 hexnut (14), 20 starnut
(15), 50 circlenut (16), any other value a plain bolt (13). Flags 2|0x10
give each bolt a random throw of +-30 degrees; with no free moby it adds the
value to `gBolts` instead, so no bolt is lost to the moby limit. The PS3
multiplayer mod implements the same feature by multiplying
the spot's count (10x as many spawns), which would overflow the 4-bit
per-spot counter above.

**20x (mod segment, `src/metal_detector.c`, the default
`metal_detector_10x_modseg`).** In a challenge-mode run each step spawns two
circlenuts instead of one hexnut: 100 per step, exactly 20x. The two get
independent random throws from the same arguments. The cave shim below
(feature `metal_detector_10x`) stays at 10x, for reference.

**Challenge mode.** `D_0015EF20` (s32, save global chunk 2, "times
completed") is incremented by the challenge-mode reset `func_00227DB0`
(US 0x226B08) and is 0 on a first playthrough, so `completes > 0` means a
challenge-mode run. It is what the Load Game list shows as "R n".

**Patch.** The `jal func_L00_002A86D8` at `func_L00_002D4398 + 0x638` is
redirected to the shim in the cave:

```
lui   $at, %hi(0x15EF20)
lw    $at, %lo(0x15EF20)($at)   # completes
addiu $t2, $zero, 50
movn  $a4, $t2, $at             # value = 50 if completes != 0 (else the caller's 5)
j     func_L00_002A86D8         # tail call, $ra still points into the detector
nop
```

Same number of spawns, each worth 50 instead of 5: exactly 10x, with the
circlenut model. 133 words over 38 sectors across the 19 levels. The shim's
encoding was checked against the SN assembler's output.

**Test plan (owner).** Challenge-mode save with the Metal Detector: find an
undrained hidden spot, observe twice as many circlenut bolts as before and
20x the bolt gain (a 50-bolt spot pays 1,000). Then a normal save:
unchanged hexnut bolts worth 5. Levels to cover: any two.

## q3: Quick select pause setting — working (owner, 2026-10-17); labels, row position and preview fixed, awaiting re-check

**Setting.** `EE_SETTING_QS_PAUSE` in src/modseg.h = `0x15EEBB`, `gCheats[11]`:
the last byte of the twelve cheat flags at `D_0015EEB0`, saved whole as the
save's chunk 7 (the save block table at `0x1A05C0` in level 0 lists every
saved range as `{address, size, chunk id}`). Retail addresses cheats 0-7
only, by constant or through the cheat list ids {1, 3, 0, 7, 4, 6, 2};
bytes 8-11 are touched by nothing but the whole-block copies, in all 19
levels, so the byte is 0 in every retail save. Off by default, kept per save
file. The first choice, `gSpecialItems[120]` (`0x13D508`), was wrong: that
array is indexed by the item ids of level pickups and the owner's oldest
saves had the byte set; builds before 2026-10-17 wrote the setting there,
so a save where it was switched On with those builds carries item 120 set.

**Pausing.** The mode-0 frame (`func_L00_00299250`) runs each world-update
group only if its bit is set in the gate word at `*(update_flags + 8)`:
1 hero, 2 mobys and tick counter, 4 particles, 8 camera (0x10 is the debug
single-step mode, 0x200 on the pad struct steps). HUD update, help update,
sound and rendering run regardless. The frame's `HudUpdate` call
(`func_L00_0023B610`, at `func_L00_00299250 + 0x838`) is redirected to
`ee_hud_update_hook` (src/quick_select_pause.c), which calls HudUpdate and
then, with the setting on, HUD slot 3's update callback equal to
`QuickSelectUpdate` (`func_L00_00238530`) and Triangle held (pad
`D_0013CA40 + 0x1C0`, bit 0x10 in the game's button layout) for more than
4 consecutive frames, clears the four bits; the frame Triangle is released
it restores them. Music keeps playing, play time stops, the ring animates
and takes input as before. Releasing ends the pause at once rather than
after the ring's 8-frame fade-out (owner's second-round feedback,
2026-10-17).

**Timings, from Going Commando (owner's request, 2026-10-17).** Read from
SCUS_972.68's program and two owner savestates (ring open; just after a hot
swap). R&C2 does not open its quick select on the press: a trigger state
machine in its level programs (`func_L00_002FC058`; state at gp-0x5C40,
countdown at gp+0x3278) counts frames while Triangle is held and opens the
ring, an overlay game state in which the world does not run, once the hold
reaches **4 frames** (gp-0x5C3C = 4, static); a shorter tap never shows it.
Its hero (level code at 0x2C367C in Oozla's program) does the hot swap: a
press loads a **20-frame** tap timer (hero + 0x24F8), a release inside it is
a tap, the first tap arms a **20-frame** window (hero + 0x24FA) and a second
tap inside it swaps to the previous weapon (hero + 0x2538 = 1) and cancels
the trigger. R&C1's hero already has the same two 20-frame timers (hero +
0x22D4 and + 0x22D6, `func_1FEED0(0x14)` for the PAL frame conversion), so
only the hold threshold was adopted: `GRACE_FRAMES = 4`. The ring itself
still appears on the press as in retail R&C1; delaying it to the 4th frame
as R&C2 does would be a patch to the hero's opener and was not asked for.

**The missed release.** The hero reads Triangle's release as the latched
edge at pad + 0x1B8, rebuilt every frame by the pad update as ~held & the
previous frame's raw buttons (+ 0x1BC, copied from + 0x1B0 by
`func_00217F68` at the start of each frame; `src/game/pad.c` in OpenRAC).
A hero frozen on the release frame never sees it, so for holds of 5 to 20
frames the double tap would die. On that frame the hook now puts Triangle
back into + 0x1B0, and the next frame's pad update derives the edge again:
the hero sees the release one frame late with its tap timer frozen where
the pause left it. Holds longer than `TAP_FRAMES` (20) are not replayed, so a
long hold never arms the window, as in retail. The gate struct is level-local
(`0x16C158` in level 0, elsewhere in others): `tools/modseg.py`'s
`LEVEL_DATA` table reads its address from each level's copy of the frame
function (the lui/addiu pair at +0x4/+0x69C).

**Menu.** The Options list gains a row "Quick Select" before Quit Game,
opening a copy of the Subtitles page (kind 0x1B) whose single toggle entry
is `{label, &flag, on 20314, off 20315}` with our flag. Pages, widgets and
rows are level-local records with pointers between them, so
`tools/gen_menu.py` finds them in each level's data record (the Options rows
by their label ids 0x4F1E..0x4F26, the list widget by its item pointer, the
Subtitles page from the Subtitles row) and generates one copy per level
into the mod segment; the patch points each level's list widget item
pointer (`widget + 0x34`) at its copy. Two more tables are indexed by the
row cursor and had to grow with the rows (the first build crashed on Quit
Game, which read past them): the Options page's description widget
(`+0x34` -> description string ids 20273..20281, one per row, sentinel 0)
and its image widget (`+0x30` -> a table of `{first sector, sectors}` per
row). The image widget (`func_00220DF0`) streams each preview straight
from the disc with `start_audio_stream_read(buffer, sector, sectors)` and,
with its flag 0x20, WAD-decompresses it in place; the core table at
0x138140 is filled at boot from the table of contents' `options_ss` group
(the one before it, 0x138108, from `help_ss`, is the Help page's), so the
executable file holds zeros there, which is why a copy taken from the file
showed no previews at all. The generator now takes the pairs from the
disc's table of contents, with the Help page's "Controls" preview at our
row (`help_ss[1]`: the Help rows are Help Log, Controls, Moves, Weapons,
Gadgets), emits per-level description arrays, and patches both widget
pointers. The row sits after Load (index 3).

**Text.** The edition's strings (`text/strings.tsv`, ids 0x5402.., five
languages with English fallback) are served from the resident segment.
`tools/gen_text.py` emits them as tables; every level's copy of the game's
`msg_string` (`func_001FE540`) has its first two words replaced by a jump
to `ee_msg_string_hook` (`src/text_hook.s`), which answers ids in the
edition's range from the tables (`src/text.c`) and for any other id
re-executes the two replaced prologue instructions and continues at the
level's msg_string + 8, so the game's own lookup and data are untouched.
This is needed because a level does not keep the global text table: in a
gameplay savestate the text system is empty (count 0), the pause menu
loads text on demand, and an enlarged global table (`tools/text_table.py`,
kept for the frontend) left the new ids unresolved in level menus
("Paradox: This message does not exist"). A first hook that re-implemented
msg_string in C read the entries base at the executable's address of that
variable (0x15F780); the level copies reach it gp-relative with a
per-level offset, so every game string came back null: the lesson is that
even gp-relative data is not at one address across levels, and the safe
pattern for a hook is to re-enter the original function. q3 uses
"Controls" (0x5402) for the row, "Controls Options" (0x5405) for the page
title, "Quick Select pause" (0x5403) for the toggle row and "Adjust
controls settings" (0x5404) for the description. Accented letters are flattened to ASCII until the font's code
page is mapped.

**HUD slots.** `HudShow(slot | flags, a, init, update, draw, b, c)` queues
a slot record (13 records of 0x90 at a level-local table: 0x17DD50 in
Veldin); `apply_pending` copies init/update/draw to record +0x10/+0x14/+0x18
and `HudUpdate` calls +0x14. The first build compared +0x8 at the
executable's table address and never saw the ring. Record layouts (from ReRAC's
menus.md, checked against the PAL data): page 0x88 = `s32 seq[14]`, parent,
kind, widget pointers from +0x40; widget 0x40 with update/draw/enter/leave
first and type data at +0x30 (toggle list: +0x34 entries, +0x38 cursor);
title widget 0x58 with style at +0x30 and label id at +0x34; list item 12
bytes `{s16 label, s16 action, u32 arg, s16 sublabel, s16 hl_timer}`, action
3 = go to page `arg`, sentinel label 0; toggle entry 0x14 bytes.

**Text table format** (`all_text`, table-of-contents group at sector
18200, 630,784 bytes, uncompressed): eight u32 offsets to sub-tables
(0 English, 1 unused, 2 French, 3 German, 4 Spanish, 5 Italian, 6 shared,
7 unused); each sub-table `{u32 count, u32 size, entry[count]}` then its
strings, an entry being `{u32 offset from the sub-table start, u32 id,
-1, 0}`, entries not sorted by id, ids up to 0x5401 in retail. The hidden
Options rows are 20257 "Video" (description 20276 "Adjust video settings",
of interest to q4) and 20261 "Vibration".

**Open points.** The page reuses the Subtitles page's kind 0x1B. The
French, German, Spanish and Italian strings are first drafts.

**Test plan (owner).** In a level: Start, Options, "Quick Select", set On;
open the ring (hold triangle): enemies, camera and particles frozen, ring
animates, selection works; release: play resumes, timer did not advance.
Set Off: original behaviour. Save and reload: setting persists.

## Goodies: Commercials — implemented (2026-10-17), awaiting owner test

**What the NTSC release has.** Under Goodies, after "'Making Of' Video", a
row "Commercials" (string 0x4FCC, description 0x4FD8 "Watch the hilarious
television commercials...") opening a page with three rows: "Decoy Glove
ad", "Devastator ad", "Morpharay ad" (0x508D-0x508F, button hint 0x5091
"Play Ad"), each a movie action (list action 10) with movie numbers 1, 2
and 0; 'Making Of' is the same action with number 3. The row is locked
(action 2, description 0x4FDB "You have to buy all Gold Weapons...") until
all ten Gold Weapons are bought, exactly like 'Making Of'.

**What the PAL disc has.** Everything: the row in the Goodies item table
(`0x1B6C80` in level 0, row 8), the page (`0x1B7C70`, kind 0x2C, list,
title, preview and button-hint widgets), the strings in every level's text
block (checked in a Veldin savestate), the four preview images (table of
contents group `commercials`, 0xE98) and the movies: the table of contents
`mpeg` group holds the Goodies movies at slots 70-74 with their PAL encodes
at 75-79, chosen by the region flag like the intro movies, so no data had to
come from the NTSC disc. The NTSC image was used only to compare.

**Why PAL hides it.** The Goodies unlock routine (`func_00228160`, an
executable function copied into every level; level 0's copy at `0x285F68`)
sets rows 5-8's actions and description ids from the skill-point and
Gold-Weapon counts in both releases; PAL's copy alone ends with
`if (D_0015EF90) rows[8].label = 0` (`sh $zero, 0x60($v0)` at +0xE8).
`D_0015EF90` is the region flag the boot code derives from SYSTEM.CNF
(`VMODE` not starting with N), 1 on every PAL console, so the list ends at
'Making Of'.

**The patch.** `tools/overlay_patch.py` feature `commercials`: that one
store becomes a no-op in all 19 levels (19 words). Nothing else changes; the
unlock, description switch and movie playback are retail code.

**Owner test to run.** With all ten Gold Weapons on the save: Goodies shows
"Commercials" after "'Making Of' Video"; the page lists the three ads with
previews; each plays (PAL encodes, 50 Hz) and returns to the game. On a save
without the Gold Weapons the row shows locked with the Gold Weapons message.

## x3b: Free movement after the wrench throw — run cancel and jump cancel working (owner, 2026-10-18)

**What R&C1 does.** The Comet-Strike (crouch + Square; the game's Moves
help names it so) is hero state 0x15 (the NTSC decomp calls it
`HERO_STATE_CROUCH_SWING`). Its movement block, case 0x15 of the per-state
movement switch (`func_L00_002180F8`, level 0 at `0x21B588`; NTSC
`00233de0.c`), sets the target speed to 0 every frame and eases the ground
speed to it with `speed_step(37, 28)`; its state update (NTSC `00242930.c`,
case 21) leaves the state only past the attack record's end frame, to IDLE.
The wrench is released at animation frame 33 (`FUN_L00_00211870(33.0f)`).
Ratchet stands through the whole throw and catch.

**What R&C2 does.** Read from SCUS_972.68's Oozla program: the crouch throw
is state 0x15 there too, and the Circle throw with the wrench equipped is
state 0x83; both share one movement block (`0x2BAE08`) that is R&C1's to the
constant, including `speed_step(37, 28)` and the release at 33, and one
entry (`0x2C0A48`, control mode 6). The difference is the state update
(`0x2C45B0`): from animation frame 34, with the left stick past 0.9, it
leaves the throw for RUN (`set_state(2)` with a 13-frame blend), and at the
record's end frame it picks RUN over IDLE when the stick is past 0.8. So
the throw is cancelled into a run as soon as the wrench has left the hand;
the wrench returns to wherever he is.

**The port.** `src/comet_strike.c`: the throw block's `speed_step` call
(level 0: `0x21B900`) goes to `ee_comet_speed_step`, which calls the game's
`speed_step` and then, in state 0x15 with no lock-on target (hero + 0xA9C),
animation frame > 34 and stick > 0.9, calls `hero_set_state(RUN, 1)` (level
0: `func_L00_00222B80`), whose entry picks the run animation and blend. The
hero's movement switch and hero_set_state are built differently in groups
of levels (the catalogue's level-0 names cover six), so `tools/gen_hero.py`
finds the call site, `speed_step` and `hero_set_state` in each level's own
program: the state table with 0x83 code entries whose state 0x15 block
calls `speed_step` (`func_L00_00212740`, shared by all 19), and the function
most often called as `f(state, 0|1)` that stores to hero + 0x2084. It writes
the three 19-entry tables the hook indexes by its own call site. The hero is core data at `0x13F450`
(state + 0x2084, animation frame + 0xAA8, stick magnitude + 0x229C). Not
ported: R&C2's Circle-with-wrench throw (state 0x83), which R&C1 has no
input for; and R&C2's auto-aim on the moving throw.

**The jump cancel (owner's request, 2026-10-18).** R&C1 already has one:
the state update's block for states 0x13-0x15 (NTSC `00242930.c` case
19-21; level 0 `0x22B938`) jumps when, past the attack record's f14 frame
and with no lock-on target, Cross was pressed within
`(int(frame) - fC) * 2` frames (`pad_pressed_within`, `func_L00_00267BA8`):
`hero_set_state(JUMP, 1)`, or with R1 held the crouch jumps
(`func_L00_00229E30`). The Comet-Strike is attack record 3 (table at
`0x17BD28` in level 0, 0x2C-byte records, level data), whose fC, f14 and
f18 are 83, 87 and 91 in every level, so the jump only opens 4 frames
before the throw ends. R&C2's block (`0x2C45B0`) is the same with two
differences, read from Oozla: its record 3 (`0x25EC90`, set for state 0x15
at `0x2C0D94`) has f14 = 35, and for state 0x15 the window is a fixed 8
frames (`movz` at `0x2C4604`; `(frame - 83) * 2` would be negative that
early). Its other records match R&C1's.

The port makes the same two changes. `tools/overlay_patch.py` feature
`comet_strike_jump` writes 35 into record 3's f14 (one data word per
level) and sends the block's `pad_pressed_within` call (level 0:
`0x22BB18`) to `ee_comet_jump_window` (`src/comet_strike.c`), which in
state 0x15 asks for R&C2's 8 frames through the level's
`scale_game_frames` (7 at 50 Hz, like the game's other jump windows) and
leaves states 0x13 and 0x14 their own windows. The lock-on test, the R1
crouch jumps and the jump itself stay the game's code. `tools/gen_hero.py`
finds the call (of the 0x83-entry state tables, the one whose entries
0x13-0x15 are a single block that indexes the attack records and calls
`pad_pressed_within` with Cross) and the record table (the block's
lui/addiu after `addiu $a0, 0x2C`), and checks record 3 is 83/87/91.
Record 3's f14 has no other reader: the block is its only use.

**No wrench attack while the wrench is away.** Retail has half the rule:
`process_hero_equipped_item_input` starts a ground swing or throw only with
the wrench moby in state 0, in the hand. It needs no more, because Ratchet
stands in state 0x15 until the catch. Moving out of the throw opened the
rest: a Hyper-Strike (state 0x14) from a jump, and a second throw from the
crouch state, whose test is only Square pressed within 15 frames with the
wrench equipped. A second throw relaunched the wrench from where it was
flying (`launch_hero_wrench` launches the wrench moby wherever it is), so
throw after throw carried it across the level.

The game keeps the flight's state: `launch_hero_wrench` sets
`g_hero.items[0].thrown` and the wrench moby's state to 10 (flying out), and
`wrench_update` turns it to 11 (coming back) and clears both at the catch.

**What R&C2 does.** It keeps the same flag (hero + 0x123A) and tests it in
three places (Oozla's program, in OpenRAC's `games/rac2`): its equipped-item
input (`func_L01_002C1A70`) returns at once while the flag is set, which
stops the swing, the Hyper-Strike and the combos; its crouch state's throw
(`func_L01_002C37C8`, case 4) adds `thrown == 0` to R&C1's test; and its
launch (`func_L00_002BA508`) does nothing while the flag is set. The
presses stay in the pad's history meanwhile, so Square pressed just before
the catch, within the window each test gives a press, starts the attack at
the catch. Measured on Oozla with scripted input: a throw, a swing and a
Hyper-Strike asked for during the flight each begin on the frame the flag
clears, never before; one Square press 0.55 s or more after the throw's
input swings at the catch (the flight ends at about 0.8 s), and one at
0.45 s does not.

**The port.** R&C2's three tests are in the level programs' code. The
edition gets the same result from the pad hook: `ee_comet_pad`
(`src/comet_strike.c`, called by `ee_pad_parse_c` in `src/strafe.c`) takes
Square, the wrench's button, out of what the game sees while the wrench is
in flight: pad 0's held and pressed words and the whole press history that
`pad_pressed_within` searches. The whole history matters: the crouch state
looks 15 polls back, and Square pressed during the throw's wind-up would
otherwise start the next throw from mid-flight. When the flight ends, the
presses taken out go back into the history, so a press just before the
catch counts as in R&C2. Square means something else on the water's surface
(the dive) and to Clank and Giant Clank, which R&C2's tests do not touch:
there the pad is left alone. It applies in play only (game mode 0, not on
the hoverboard).

Tested in PCSX2 on a Challenge Mode save (Aridia), the same scripted input
before and after. Before: a throw repeated during the flight relaunched the
wrench, which got 39.9 units from Ratchet (8.6 for one throw), and a
Hyper-Strike began with the wrench away. After: no swing, Hyper-Strike or
throw begins until the catch; repeated throws each leave from the hand and
the wrench stays within 8.6 units; a Square press 0.06 s before the catch
swings 0.02 s after it, and presses 0.16 s and 0.44 s before it do
nothing (R&C1's swing window is 7 frames); a throw made standing still is
unchanged. Not tested: the water's surface and Clank during a flight.

## x5: Strafing on L2 and R2 — first increment (movement) implemented (2026-10-17), awaiting owner test

**What R&C2 does.** Read from SCUS_972.68's Oozla program. Its hero input
pass (`0x2B40A0`) reads L2 or R2 held (pad + 0x1A0 & 3) and marks the hero
strafing (hero + 0x1454 = 1; a locked target replaces the 1). Its RUN
movement (`0x2BBCDC`) then, instead of turning toward the stick, calls its
strafe facing routine (`0x2B3F30`): the stick heading is saved (hero +
0x1458), the move heading (hero + 0x1A0) is set to the camera yaw (camera
+ 0x158), the hero turns toward it (`turn(0, 0.037, 0.25, 0.20)`), and the
planar velocity is later set along the saved heading
(`set_planar_vel(hero + 0x1458)`, `0x2BC274`). Ratchet faces where the camera
looks and slides where the stick points. Both triggers together is the
lock-on strafe, which the edition does not take over.

**What R&C1 has.** The RUN movement block (state 2; NTSC `00233de0.c` case
2; PAL level 0 `0x21C6D8`) already has every piece: `stick_target`
(`func_L00_00211F80`) turns the stick into the move heading (hero + 0x180)
relative to the camera yaw (`0x166ED8`, lit data, the same address in all 19
levels); `turn_to` (`func_L00_002124E8`) or, with the stick hard over, the
pivot turn (`func_L00_002125F0`) turns the facing toward it; and
`set_planar_vel` (`func_L00_00212790`) sets the velocity along the facing
(99999) or, in the drift case, along the heading.

**The port (this increment).** `src/strafe.c`, sites from `tools/gen_hero.py`
(the RUN block's calls in order: turn_to, pivot, turn_to, speed_step,
set_planar_vel twice):
- The pad begin-frame's parse call (`func_00217F68 + 0x1C4`) goes to a hook
  that, for pad 0, records L2/R2 held and clears bits 0x3 from held,
  pressed, released, raw and their copies (+0x1A0 .. +0x1C8, +0x348). L2
  and R2 only mirror L1 (look) and R1 (crouch) in R&C1, so this frees the
  triggers without touching any button test in the hero.
- The two `turn_to` calls and the pivot call of the RUN block go to hooks
  that, with a trigger held in state RUN, save the stick heading, set the
  heading to the camera yaw and turn toward it with R&C2's rates
  (`turn_to(0, fss*0.037, fss*0.25, ft*12.2)`); otherwise they call the
  original.
- Both `set_planar_vel` calls go to a hook that, after a strafe turn, puts
  the stick heading back and sets the velocity along it.

**Not yet.** Strafe animations (R&C1's Ratchet has 134 sequences and no
side-step or backpedal cycles; the run cycle plays whatever the direction),
the standing strafe stance (R&C2 turns to face the camera on L2 even with
the stick centred), R&C2's speed ramp and slower backpedal, and the camera
(R&C1's follow camera may try to swing behind the movement; R&C2's strafe
camera holds). These are the next increments.

## x5: Strafing — second increment: the camera, and the hover kept as it was (2026-10-17), awaiting owner test

**Owner's test of the first increment.** Facing and movement right; the
camera "follows Ratchet in the direction he's moving" and makes the
strafe hard to control. Asked for Going Commando's strafe camera.

**What R&C2 does.** Its hero camera pass (Oozla program, `0x4224D0`; the
strafe branch at `0x425F70`), when the hero is strafing with a trigger
held and not in states 0x7E, 0x81 or 0x82, sets four things on the active
follow camera through the camera's own setters: auto-turn off (camera
state + 0x10 = 0, `0x427D58`), a slide started (+ 0x136 = 1, `0x427E38`),
the lateral spring to stiffness 0.04 and damping 0.2 (`0x427D80`), and the
three stiffness timers (+ 0x12, + 0x14, + 0x16) cleared; then it skips the
normal stiffness logic for the frame. The follow camera's auto-turn is what
swings the eye behind the direction of travel; with it off the camera
keeps its yaw and only the right stick turns it, which is the R&C2 strafe
feel.

**What R&C1 has.** The very same block, with the same setters and the
same numbers, in the follow camera's per-frame overrides
(`func_L00_002E74B0`; NTSC decomp `follow_camera_apply_overrides`):
`FUN_L00_002e8568(0)` (auto-turn off, state + 0x10), `follow_camera_start_slide()`
(+ 0x116 = 1), `FUN_L00_002e8590(0.04f, 0.2f)` (lateral spring), `h12 = h14 =
h16 = 0`, `return`. R&C1's camera state is R&C2's minus 0x20 from + 0x20 on;
the setters refuse while the record's + 0x86 is set in both games. R&C1
gates the block on `hero state == 0x81 && pad raw held & 3`: state 0x81 is
the **thruster pack's hover**, whose movement block (NTSC `00233de0.c`
case 0x81) reads L2/R2 itself to turn toward the camera yaw, R&C1's own
primitive strafe. The auto-turn is switched back on by the camera's
approach pass (`func_L00_002E72E8`) at the end of every frame, so the hold
lasts exactly as long as the condition does.

**The port.** `tools/overlay_patch.py` feature `strafe_camera`: in each
level's own build of `func_L00_002E74B0` it finds the test sequence
(`addiu $a0, $zero, 0x81; lw $v1, 0x2084(hero); bne; lw; lui/lw pad + 0x1A0;
andi 3; beqz`), turns the `bne` into a `nop` and points the `lui`/`lw` at
the mod segment's `ee_strafe_held` (the pad hook's L2 | R2 of pad 0). The
block then runs whenever a trigger is held: in the hover exactly as in
retail, and now while strafing on foot. No other word of the camera code
changes; the stiffness logic and the right-stick turn are retail's.

**The hover, kept as it was (owner's request).** The first increment's pad
hook hid L2/R2 from the whole game, which also took them from the hover's
own `held & 3` test and from this camera branch, so hovering had lost its
retail strafe. The hook now records the triggers and returns without
clearing them while the hero's state is 0x81; the hover sees retail input
and runs retail code. (Entering the hover is R1 as before; R2's mirror of
R1 was given up with the first increment, by design.)

**Verification.** Rebuilt; the three patched words checked by disassembly
in levels 0, 7, 13 and 18 (nop; `lui $v1, 0xA; lw $v0, 0x35F4($v1)` =
`ee_strafe_held`), the pattern found exactly once in all 19 levels at
build time; the pad hook's disassembly shows the flag stored and the
scrub skipped when hero + 0x2084 == 0x81. Owner test: strafe sideways and
back on foot, the camera should hold its direction and only turn with the
right stick; release, the follow camera should resume at once; hover with
the thruster pack and hold L2/R2, which should behave as in retail.

**Not yet.** Strafe animations, the standing strafe stance, the slower
backpedal, strafe jumps and flips (next increments).

## x5: Strafing — third increment: jumps and flips (2026-10-17), awaiting owner test

**What R&C2 does.** Read from SCUS_972.68. Its jump-press handler
(`0x2C2420`, called from the idle, run and landing updates) is R&C1's
`func_L00_00229348` line for line (X pressed within a window; with crouch
held and a fresh press, the high jump; otherwise a plain jump unless the
caller wants only the crouch jumps) plus one rule: strafing with the stick
past 0.9, when the stick's direction class (`0x2BEA58`) is not forward, it
enters state 0xB. State 0xB is the flip family in both games: R&C1's entry
(NTSC `hero_set_state.c`, case 0xB) classifies the stick against the
facing (`func_L00_00222580`: 2 forward, 3 back, 0 and 1 the sides) and
plays animation 0x1C + class, which are the side flips (0x1C, 0x1D, with
the mirror option swapping them) and the back flip (0x1F), and the flip
travels along the move heading at the take-off speed. In R&C2 the same
ids are 0x1C + class with 0x1E added for the forward class, which the
strafe never uses. In the air, R&C2's jump block (`0x2BD34C`) turns toward
the heading (the camera yaw while strafing) and sets the planar velocity
along the stick heading (`0x2BD4C4`), and its air control (`0x2B7360`, at
`0x2B7920`) turns toward the camera yaw every frame while strafing. R&C2
also makes a jump from the run a plain jump rather than a run-jump while
strafing (`0x2C4A08`).

**The port.** Hooks found per level by `tools/gen_hero.py`:
- The four calls of `func_L00_00229348` go to `ee_jump_press`
  (`src/strafe.c`): the game's handler is called for the crouch jumps
  only; then, if X was pressed (re-read with `pad_pressed_within`, a pure
  query), strafing with the stick past 0.9 and a class other than forward
  enters state 0xB, R&C1's own flips; otherwise the plain jump as before.
  So a sideways strafe jump is a side flip and a backward one the back
  flip, with R&C1's animations.
- The jump block's first `turn_to` and `set_planar_vel` (the first five
  frames of a jump) and the air control's plain-jump `turn_to` (the one
  whose rate is hero + 0x414) go to hooks that, while strafing, turn
  toward the camera yaw and move along the stick heading, as the run.
- Not ported: the plain-jump-instead-of-run-jump rule. R&C1 picks the
  run-jump only with the heading within 60 degrees of the facing at speed,
  so it still appears when strafing straight ahead at a run; its call is
  not found by pattern in the level programs. Harmless.

**Standing stance and backpedal, dropped.** Reading R&C2's code found
neither: its `stick_target` keeps the facing as the heading with the stick
centred in both games (no turn to the camera while idle), and no speed
scaling by direction exists; the only strafe speed rule is a five-frame
penalty on a quick left-right reversal (`0x2B3F30`). The strafe animations
remain the open item.

**Verification.** Rebuilt; the four trampolines and the two C hooks
checked in disassembly (register moves; stick at hero + 0x229C, 0.9, Cross,
states 0xB and 7, class 2, the crouch-only flag); the seven patched sites
checked against the trampolines in levels 0, 7 and 18 and found by pattern
in all 19 at build time. Owner test: strafe sideways and press X (side
flip), strafe back and press X (back flip), strafe forward and press X
(plain jump or run-jump), hold a trigger through a jump (Ratchet keeps
facing the camera and drifts along the stick); crouch jumps and the hover
unchanged.

## x5: Strafing — fourth increment: R&C2's flips, the run twist, a backpedal (2026-10-17), awaiting owner test

**Owner's test of the third increment.** Camera and movement good. The
strafe flips felt stiff and "side-flips tend to trigger forward corkscrew
flips"; R&C1's non-strafe movement must not change. Go ahead with the
twist; a backward-stepping cycle is wanted too (R&C2 has one, R&C1 not).

**The flips, compared.** Both Ratchets carry the same four flip sequences
(slots 0x1C-0x1F, 33 frames each; R&C2's are the same data in its packed
frame format, read from the R&C2 class in a RAM dump, `0x1202F80`, 157
sequences). From the pelvis rotation in R&C1's data: 0x1C and 0x1D are the
two side flips (a 335-degree roll with a twist, the "corkscrew"), 0x1E and
0x1F the two somersaults. So the look is R&C2's own; what differed was the
motion and the choice:
- R&C2's flip air control (`0x2B75AC`) is R&C1's (`FUN_L01_00234b40`, the
  state 0xB branch) plus one strafe path (`0x2B760C`): the horizontal
  speed (hero + 0x458) starts at frame_time * 5 instead of 0 and follows
  the stick, approached at frame_time^2 * 37 toward max(stick * frame_time
  * 5, frame_time * 2); the ground speed is kept at the current horizontal
  speed; the "drift back toward the take-off yaw" term is dropped
  (take-off speed + 0x454 = 0). R&C1's flip only gains speed after the
  apex, hence the stiffness. Ported: the two `approach_value(&hero +
  0x458)` calls of the air control go to `ee_flip_approach`, which takes
  R&C2's path while a strafe flip is in the air; the jump-press hook seeds
  the speed at take-off when the stick is past 0.3 (R&C2's condition).
- R&C2 classifies the flip from the stick relative to the camera (its raw
  stick classes); R&C1's entry classifies against the facing, which lags
  the camera while strafing, so a sideways stick near a camera turn could
  read as a different class. The hook now classifies against the camera
  yaw and sets the flip animation itself (0x1C left, 0x1D right, 0x1F
  back; the mirror option swaps the sides as the game does) and the class
  the air control reads (hero + 0x450). Crouch flips outside the strafe
  are untouched.

**The run twist.** R&C2 has no strafe run cycles. Its run block calls a
helper (`0x2B8078`) that, while strafing with the stick past 0.15, not in
a flip and not backpedalling, writes the angle between the stick heading
and the facing into the hero's per-joint ease table: hips + angle (table
+ 0x68), torso - angle (+ 0x118), spring rates 0.037/0.27 and 0.025/0.27
(+ 0xA4/+ 0xA8, + 0x154/+ 0x158), skipping the normal lean. R&C1's lean
helper (`func_L00_00215A90`; NTSC `FUN_L00_00215340`) writes the same
table (NTSC `D_L00_0017A680`; PAL level 0 `0x17A780`, per level from the
rate setter `func_L00_0020A858`) from the turn rate: records of 0xB0
bytes, lean at + 0x60 and + 0x118, rates at record + 0x44/+ 0x48, the same
layout. The helper's six calls in the movement switch go to `ee_twist`,
which writes the table R&C2's way while strafing and calls the helper
otherwise. The legs follow the movement, the torso the camera, over
R&C1's own walk and run cycles.

**The backpedal.** R&C2 plays a 30-frame backward step (its slot 0x14; in
R&C1 that slot is the 14-frame stop) when the stick class is "back" past
0.15 (`0x2C2560`), at speed max(ground speed * 25, 0.7) capped at 2.2, and
returns to the walk/run cycle with a 7-frame blend. R&C2's cycle is in the
packed format the game decodes at run time, so carrying it over needs
that format decoded, a separate job. Until then the edition builds a
reversed copy of R&C1's run cycle (slot 4, 23 frames) when first needed:
once loaded a sequence is a 0x1C-byte header and a table of frame
pointers (`update_moby_animation_state` reads `seqs[seq]->frames[frame]`),
so the copy is the header with the pointers in reverse order and no
triggers, installed in the free slot 200 of the hero's class (134 of 256
used; `set_hero_animation` and the state updater do not check the count).
The run animation updater's call in the RUN update goes to `ee_run_anim`,
which plays and paces the backpedal R&C2's way and hands back to the
updater, with R&C2's blend, when the stick leaves the back sector.

**Verification.** Rebuilt; the ease table's address checked in the
generated level tables (levels 0, 7: `0x17A780`; 18: `0x17B100`); the
three trampolines and the hooks checked in disassembly (R&C2's constants,
the table offsets, slot 200, moby + 0x53, the speeds and blends); the nine
new patched sites checked against the trampolines in levels 0, 7 and 18
and found by pattern in all 19 at build time. Owner test: strafe sideways
and back and watch the hips/torso twist; strafe back (backward step, run
cycle reversed for now); side and back flips from a strafe should travel
with the stick and feel like R&C2's; crouch flips, the normal run and the
hover unchanged.

## x5: fourth increment, fix (2026-10-17): the backpedal slot and the flip blend helper

**Owner's test.** Loaded and ran fine; holding R2 and moving crashed with
"Jump to unmapped recLUT page (PC 0x70030c00)".

**Cause 1.** The backpedal sequence was installed in slot 200 of the hero's
class, but the class keeps only 162 slot entries: its mesh packet table
starts at + 0x2D0 (header word 0), right after slot 161. Writing slot 200
put a pointer into the packet table and the renderer followed it. Now
slot 140 (134 used; 134..161 are zero padding in every level checked:
0, 5, 18), with a guard: the install is skipped when the slot would reach
the packet table or is not empty, and the hook then leaves the game's
cycles alone.

**Cause 2 (latent).** The flip's animation blend called
`scale_game_frames` at `0x1FEED0`, a mid-function address copied from a
level call site; the PAL function is `func_001F98C0` (NTSC
`FUN_001f96f8`). Fixed; it would have crashed the first strafe flip.

**Verification.** Rebuilt; hooks checked in disassembly (slot 0x8C, the
packet-table guard, the helper's address) and the nine sites in levels 0,
7, 18.

## x5: Going Commando's backward step, converted (2026-10-17), awaiting owner test

**Owner's request.** The real R&C2 cycle, not a stand-in.

**Where R&C2 keeps it.** Like R&C1, each level archive's core index points
(+ 0x78) at a 256-slot table of core offsets for Ratchet's sequences, with
157 slots used; the armor WAD holds only his mesh. A sequence is the same
0x1C-byte header and frame-offset table as R&C1's, but every frame offset
carries 0xF in its top nibble and the frames are packed; the engine
expands a frame at animation time into the layout R&C1 stores on disc.
The expander is a hand-written routine at `0x308B20` in SCUS_972.68,
transcribed in `common/rac2_anim.py`:
- after the triggers, the sequence's packed data: a u32 of three
  bit-fields giving the frame parts' offsets, a base pose of three s16 per
  joint, the scale and translation record counts and their base records;
- a frame: u16 1/rate, u16 (header word + 4), a bitstream of 10-bit deltas
  (three per 32-bit word, low bits first), s16 replacements, s8 deltas, one
  w sign bit per joint, then the record flags and values;
- per joint, x/y/z start from the base pose and the base's low two bits
  choose: keep, add s8 * 4, add 10-bit * 4, or replace; w is rebuilt as
  sqrt(1 - |xyz|^2) in 1/32768 with the sign bit, clamped to 0x7FFF;
- each record component starts from its base record and two flag bits
  choose keep, add s8 * 4, or replace with 16 bits.

**Proof.** `python common/rac2_anim.py validate` decodes R&C2's run, walk
and jump sequences (slots 4, 3, 6) and compares them with R&C1's own, which
both discs carry: rates and header fields identical; quaternion components
within 6/32768, the packed format's 2-bit quantization (deltas are
multiples of 4); every R&C1 scale and translation record present with the
same values, R&C2 adding rest-pose records R&C1 leaves implicit.

**In the edition.** `tools/release.py` runs `rac2_anim.py emit 0x14`, which
reads the owner's R&C2 disc (`baserom/SCUS_972.68.iso`)
and writes `build/modseg/gen_anim.c`: the 30 frames (1264 bytes each) and
the sequence header with their addresses, 37 KB in the mod segment (now 56
KB at 0xA0000). The run animation hook installs the header in slot 140 of
the hero's class and plays it as before (R&C2's pacing and blends). The
reversed run cycle is gone.

**Verification.** Rebuilt; the segment's 30 frames compared byte for byte
with the converter's output; the header's counts and the 16-byte-aligned
frame addresses checked; the install's store (slot 140) checked in
disassembly; the nine strafe sites unchanged. Owner test: strafe back and
watch the backward step; forward and sideways unchanged.

## x5: the strafe crash, found and fixed (2026-10-17)

**Owner's report (twice).** Everything ran until a trigger was held while
moving: "Jump to unmapped recLUT page (PC: 0x70030c00)". The slot fix of
the previous entry did not change it.

**Reproduced.** With PCSX2's PINE interface and the mod segment's new
debug pad (`docs/DEBUGGING.md`), the save was loaded and R2 + stick held
by script: the same exception on the first strafing frame, and the hook
trace said the twist hook was running.

**Cause.** The twist, the stick classes and the flip blend called three
executable helpers at their boot-executable addresses (`0x1FA790`
fast_subtract_rotations, `0x1FA850` fast_difference_between_rotations,
`0x1F98C0` scale_game_frames). Only the core below `0x15F000` is resident
in R&C1; above it every level program is linked afresh, and each level
carries its own copy of these helpers at its own address (the catalogue
lists them: `func_001FA790`, `func_001FA850`, `func_001F9850`, 19 places
each). In a level the boot addresses hold level data, so the first call
executed data and jumped into nowhere. The slot write of the previous fix
was real but not this crash.

**Fix.** The three helpers go through the level tables (`DECLARE_LVL`),
like every other level function the edition calls. Checked in the
emulator with the scripted scenarios: strafing in all four directions,
strafe side flip, strafe jumps, plain crouch flip, no exception; the twist
records ease to +90/-90 degrees in a sideways strafe and back to 0 in a
plain run; the backpedal plays slot 140 at R&C2's pacing and hands back to
the run cycle on release.

**Kept.** `tools/pine_pad.py`, `tools/pine_scenarios.py` and the debug pad
and trace in the mod segment (inert unless written), with
`docs/DEBUGGING.md`.

## x5: no foot slide when a strafe ends (2026-10-17), awaiting owner test

**Owner's request.** Everything works; the stopping foot slide Ratchet does
at high speed should not happen while strafing.

**What R&C1 does.** The run update, when the stick is released past
frame_time * 2.7 of speed (NTSC `00242930.c`, the RUN case), enters STOP
one of two ways: `hero_set_state(STOP, 1)` at high speed with a steady
stick history (the entry plays the skid, animation 6 or 5 from frame 4),
else `hero_set_state(STOP, 0)` followed by animation 0x14 from frame 7.
Both then decelerate in STOP until the ground speed reaches 0 and only
then hand to IDLE, which is the slide itself.

**The port.** Both calls are found per level by `tools/gen_hero.py` (the
speed constants 4.4 and 0.8, the `bc1f` to the shared tail and the
fall-through call) and go to `ee_stop`. While a trigger is held the hook
enters STOP without the entry animation, zeroes the ground, target and
current speeds and the planar velocity, so the next STOP update goes to
IDLE at once, and shows the short stop pose over the game's 9-frame
blend. Without a trigger both stops are the game's. The high-speed call
is a shared tail that other paths reach with other states; the hook
passes those through unchanged. A first cut hooked only the high-speed
entry and kept the deceleration; the owner saw the slide continue.

**Verification.** Rebuilt; the hook's stores (the five speed fields, the
animation, frame and blend) checked in disassembly; both sites checked in
levels 0, 7 and 18 against the trampoline and found once per level at
build time. Owner test: strafe at speed and release the stick with the
trigger held: Ratchet should stop on the spot; release both and he should
skid as before.

## x2: Charge Boots — first step (2026-10-17): the item, its icon and its menu cell, awaiting owner test

The reward and the gold model come later; this step makes "Charge Boots" a
gadget the player owns and can equip from the Gadgets page. Equipping it
attaches the Grindboots model and grants nothing else.

**Item 36.** The game's item records (0x4C bytes each: name and description
text ids, equip slot, attach bone, moby class, icon, 37 of them) are part
of every level's data record. Record 36 is an unused copy of the Devastator
in retail: no grid shows it and no vendor sells it, and the loops that walk
the table run to 37. The per-item byte arrays the id indexes (owned flags
at 0x13D5C8, gold-weapon flags at 0x13E620) hold 40 entries (the
challenge-mode reset copies them whole, 0x28 bytes), so id 36 is in range.
`tools/gen_items.py` finds the table in each level (icons 0xEA60 + id at
record +0x38) and rewrites record 36 per level as the Grindboots record
(slot 1, class 0xC3 on both feet, same bone) with name 0x5406, description
0x5407, "works on" 0x5408 (text/strings.tsv) and icon 0xEA84. The boots
grid of the Gadgets page (Grindboots, Magneboots: a 1x2 grid widget, cells
{icon, frame, kind, id, stream}) gets a third cell: the generator emits a
three-cell copy per level into the mod segment and `tools/overlay_patch.py`
(feature `charge_boots`) points the widget's cell pointer (+0x48) at it and
sets its column count (+0x44) to 3; the grid draw spaces columns from the
count. The equip handler (`update_menu_grid_selection` in the NTSC decomp)
writes the id into the slot the record names, and the gadget loader
attaches the record's class, so nothing else needs to know the id.

**Owned.** Until the Challenge Mode reward exists, `ee_charge_boots_frame`
(src/charge_boots.c), called from the HUD update hook, sets the owned flag
every frame. The flag is saved with the game like any item's.

**Icon 0xEA84.** HUD icons live in the HUD header (table of contents 0x14F8,
3 sectors): an icon table {id, frames, first frame}, frame references
{palette page, image page} and page tables {source address, GS block, log2
size}. Page addresses are bank offsets until `LinkHudBank` adds the bank's
address to the pages in that bank's index range (header +0x14 / +0x34 hold
the ends); pages past the last range are never relinked or uploaded with a
bank, and `GetFrameTex` fetches a page from its address on first use. So
the icon's two 32x32 frames (black, white while equipped; every gadget
icon's two frames share palette pages 5 and 6, tile colour included) are 2
KB in the mod segment (`ee_icon_charge_boots`, build/modseg/gen_icons.c),
and `tools/gen_hud.py header` writes build/hud_header.bin: the retail
header plus one icon row, two frame references and two image pages at the
segment's address. The patcher writes it over the header's sectors, so no
HUD bank is recompressed. `tools/gen_hud.py emit` converts
art/charge_boots.png (32x32 RGB) to the frames with the Grindboots icon's
palette entries, the white frame by the same black-to-white entry mapping
the Grindboots frames show. The hud header is re-read from the disc at each
level load, so the pages' GS allocations start clean like every other page's.

**Pipeline.** The release build runs gen_items.py and `gen_hud.py emit` before the
mod segment and `gen_hud.py header` after it (the header needs the pixels'
address). In-place route only; the wrench route does not carry the header.

**Test plan (owner).** Pause, Gadgets: a third boots cell with the new icon,
black; equip it: the icon turns white, Ratchet wears the Grindboots model;
the name and description read "Charge Boots". Grind rails need not work
with it. Check Magneboots and Grindboots still equip, and that a save made
with it equipped loads.

## x5: the strafe stop, measured and finished (2026-10-17)

**Owner's report.** Still a skid when stopping while strafing.

**Measured in the emulator** (the PINE harness, sampling state, animation,
speed, the momentum vector at hero + 0x150 and the moby position every
frame or two):
- Trigger kept while the stick is released: the previous build already
  stopped dead (STOP, animation 0x14 from frame 7, speeds 0, position
  frozen at the release point).
- Trigger and stick released together, which is how one stops in play:
  the retail skid (STOP, animation 6, momentum decaying over half a
  second, about 1.3 units of slide), because the trigger reads as released
  a frame or two before the game decides the stop.

**Fix.** The pad hook keeps a six-frame grace after the trigger is
released and the stop hook honours it. Two further details from the
measurements: the slide is carried by the momentum vector at hero +
0x150 that set_state copies from the last displacement and the idle/stop
movement block adds to the velocity each frame (FUN_L00_00216710), so
the hook zeroes it too; and both STOP entries of the run update are
hooked (the high-speed skid and the low-speed stop).

**Verified in the emulator after the fix.** Both released together: STOP
with the short pose, speed and momentum 0, position frozen. Trigger kept:
the same. Plain run stop without a trigger: the retail skid, unchanged.

## x2: Charge Boots — second round (2026-10-17): the icon, the preview, the equip and the box, awaiting owner test

Owner's first test of the build above: a narrow Foot Items box, a broken
preview, a missing-icon placeholder, and the boots never equipping. Found
and fixed:

- **The icon came from the wrong file.** Every level's data archive carries
  its own copy of the HUD header and banks (`wrench`'s level_data_wad.cpp;
  the archive's header at +0x20 lists them), and the level loader builds the
  HUD arena from that copy, not from the global file at table of contents
  0x14F8 (that one serves the frontend). The copies differ (some levels carry
  extra icons) and most have no room to grow, so the disc copies are left
  alone: the loader's header copy (`func_002032D0` + 0xB8, `jal` FastMemCopy)
  is redirected to `ee_hud_header_copy` (src/hud_icons.c), which copies the
  retail header and rebuilds the four tables in a resident buffer with the
  icon added, then points the header's offsets at them.
- **Then the icon showed other textures.** GetFrameTex's GS allocations are
  transient: `SetupGifPaging(0)` (func_001F4630) clears the GS block of every
  image page below the last bank range's end before each menu draw. Pages
  past the ranges (the first attempt) kept a stale block and drew whatever
  had been uploaded there since: other icons, font glyphs. The two pages now
  sit at the end of bank 1's range (the later banks' pages, frame references
  and range ends shift by two), and since `LinkHudBank(1, bank)` adds the
  bank's address to every page in that range, the loader's call to it
  (+0x190) is redirected to `ee_hud_link_bank`, which links as retail does
  and then points the two pages at the pixels in the segment.
- **The preview spawned inside the camera.** The item preview's placement
  table (`D_001E0708`, `ItemPreviewPlacement[36]`, 8 floats each) ends at
  item 35; item 36 read the words of the next table as its position. A
  37-entry copy (`ee_preview_placements`, item 36 = the Grindboots entry)
  lives in the segment and the lui/addiu pairs in `func_0021F238` (+552,
  +560, +576, +584, +604) and `func_0021F6A0` (+80, +88, +108, +116, +140)
  are pointed at it in every level.
- **The boots never equipped.** Item id 36 is the hero's "temporary item"
  sentinel: `hero_switch_item` (NTSC decomp) moves a pending id into
  `hero.selected_item` but writes the persistent equipped array
  (`D_00141760`, per slot, saved) only when the id is not 0x24, and the item
  mobys are created from that array. Every other use of the sentinel is about
  slot 0, so `ee_charge_boots_frame` sets the boots slot's equipped id
  whenever the hero has the Charge Boots pending or selected; retail's
  switch overwrites it for any other choice.
- **The box.** The Gadgets page record (kind 4) pairs its 14 widgets with 14
  sequences of the menu panel class 0x472, one panel moby per widget
  (`moby_anims[i]` / `screens[i]`, NTSC menu_system.h); the box's size comes
  from the sequence (the grid draws its columns from the panel's width,
  pvars +0x40). The boots grid is widget 10 with sequence 0x26 (1.43 wide);
  the Head Items grid's sequence 0x25 is 2.04 wide. The page word is patched
  per level to 0x25 (gen_items.py `panel`). Whether the sequence also fixes
  the box's position is what the owner's test will show; if the box moves
  onto the Head Items box, a copy of sequence 0x25 moved down has to be
  installed in the class at level load, the way the backpedal was.

Also found on the way: `tools/pine_pad.py` could never load its symbol file
(a `/` bound tighter than `.read_text()`); fixed.

## x2: third round (2026-10-17): the menu texture regression, and the box in its place, awaiting owner test

- **Every pause-menu texture broke** in the second-round build. The HUD
  header's image page range ends are 8 words at +0x34; the loop shifting
  them ran over 16 and so incremented the words after them: the bank sizes
  and the "bank present" flags at +0x54.. (unk54..unk64 in OpenRAC's
  loaders.c), which made the loader treat the two empty banks as present.
  Fixed to the 8 real entries.
- **The Foot Items box** with the Head Items sequence sat on the Head Items
  box: the sequence carries the place as well as the size (the 5-joint panel
  class 0x472: a root and four corners; each sequence slides the box in over
  7 frames, the last frame being the resting box). `tools/gen_items.py`
  now builds `ee_panel_seq`, the Head Items sequence with every frame's
  root translation moved down by the difference between the two boxes'
  final heights (-3442 packed units, 3.36), as a sequence header plus
  frame addresses in the mod segment, and `src/charge_boots.c` installs it
  in slot 219 of the class (219 retail sequences; the table has room before
  the packet table at +0x28AD0) once per level, through the class tables
  (id -> slot byte at `D_001B3E40`, slot -> data at `D_001B3580`; both
  level-local, `LEVEL_DATA` entries from `func_00226720` and
  `func_00205270`) or through a panel moby while the menu is open. The
  Gadgets page word is patched to 219.

Pipeline note: `pack.sh --quick` numbers its output when the previous
image is open in an emulator, so the newest `executive-edition*.iso` by
time is the current build.

## x2: fourth round (2026-10-17): the texture regression's real cause

The 8-entry loop was a bug but not the one breaking every icon: the
bank-link hook addressed the HUD arena at the executable's `D_0019A4E8`,
and that variable is above the resident core, so in a level that address
is unrelated memory, which the hook then "linked" by adding the bank's
address to whatever it found there (the level-local copy is at 0x17E5D8 in
Veldin). The attract demo looked fine because it runs the frontend's
unpatched copy of the loader. The hook now goes through a trampoline that
passes its return address, learns the level from the call site and reads
the arena from a `LEVEL_DATA` table built from the loader's own lui/addiu
(`hud_arena`). Checked live: the arena, the rebuilt tables with icon
0xEA84 at the end, and the two pages' sources inside the segment.

## x2: Going Commando's Charge Boots model, and the wrench route made whole (2026-10-17)

**The model.** R&C2 names its items in a weapon table in the boot program
(`g_weaponTable`, 0xE0-byte records): record 54 has the "Charge Boots" text
(0xA9F), the foot slot and moby class 0xE70 (3696) on both feet, the same
shape as R&C1's Grindboots record. wrench's unpack of the owner's R&C2 disc
holds that class (5 joints, 3 sequences, 18 mesh and 5 metal packets, one
128x128 texture, scale 0.1458, like the Grindboots). `mobyconvert` in the
edition's wrench fork rewrites it in R&C1's format; R&C1 vertex tables end
with per-vertex colour multipliers that R&C2's lack, so the fork's writer now
generates neutral ones (0x80, the only value on the R&C1 disc). The result
decodes with OpenRAC's independent R&C1 moby decoder (1,591 skinned
vertices). `tools/gen_boots.py` builds `build/boots_bank`, a wrench asset
bank with the class as id 2000 (R&C1 indexes ids in a 0x800-entry table and
uses up to 1973) and a reference to it in every level's class collection;
the fullest level (Oltanis Orbit) goes from 220 to 221 of the engine's 224
class slots, gadget entries included. Item 36's record then names class 2000
(`gen_items.py --boots-class 2000`). Nothing from either disc is committed.

**wrench's mipmaps (chaoticgd/wrench#286), fixed in the fork.** Measured on
PAL Aridia: a mipped R&C1 texture (types 3 and 4; type 1 has none) stores a
half-size image right after its pixels, which the game reads as mip level 1,
and a quarter-size image in GS RAM, both box-filtered (within 1.9 and 2.7
RGB units of the block averages). Upstream wrench wrote no half image, so
mip 1 was the next texture in the pool (98.7 from the average), and point
sampled the quarter (22.7). The fork writes both, filtered (1.7 and 2.0).

**The wrench route carries the edition.** `tools/pack.sh` without `--quick`
now packs the game bank, wrench's overlay, `mod/` and the boots bank with the
fork, then runs `overlay_patch.py --iso` against the packed image (level
locations read through the table of contents and level headers, which works
on wrench's layout where the editor's disc reader does not) and writes the
sectors in place with `common/apply_patches.py`. The Options page previews,
which are streamed by sector, are refreshed at runtime from the tables the
game fills at boot from the table of contents (`EE_OPTIONS_SS`, `EE_HELP_SS`),
so each image streams its own. `--quick` stays as it was, with the
Grindboots model.

**Status at the end of 2026-10-17, tested in PCSX2 on the owner's Hoven save
(wrench route).** The edition boots and loads; the Charge Boots icon and the
R&C2 model show in the Gadgets page. But every item Ratchet carries or wears
(Clank, the Heli-pack, the weapons in the menus, the boots, the infobot)
draws with corrupt garbage instead of its texture, as in upstream wrench
builds (the "texture errors in menus" of #286). Measured and ruled out:
- the retail rule for those items' textures is type 1, no mips (33 textures
  in Hoven, 39 classes over the 19 levels, never mixed with other types);
  the fork now unpacks them as `stash_textures` and packs them as type 1
  without mips (bank `assets/wrench/rac1-pal-fork`, `GAME_BANK` in pack.sh),
  which matches retail but does not fix the corruption;
- texture pixel offsets in the core are now identical to retail's;
- the GS RAM upload is consistent (the uploader's running cursor equals
  every entry's stored address, in retail and in the wrench image), so the
  palettes are where the texture entries say.
Still unknown: how the engine keeps those items' textures (the per-frame
moby texture streaming is not decompiled to C yet). The quick route is
unaffected and still wears the Grindboots model.

## x2: the R&C2 Charge Boots model in game, without wrench (2026-10-18) — working, verified in PCSX2

`tools/pack.sh --quick` now builds the image the edition ships: the owner's
disc copied, the level code patched in place, and the Charge Boots class
spliced into every level's data archive by `tools/splice_boots.py`, which
appends the 19 new archives to the image and points each level header at its
copy. Nothing else on the disc moves, so the wrench route's carried-item
texture corruption does not arise. Verified in PCSX2: on the owner's Hoven
and Aridia saves the level loads, Clank, the Heli-pack and every menu icon
draw correctly, the Charge Boots cell previews R&C2's model with its own
texture, and once equipped (boots slot 36) Ratchet wears R&C2's Charge Boots.

What the game requires, found by changing one thing at a time on Hoven
(every failure hung the load at stage 7, waiting for the level's sound bank):

| Change | Result |
|---|---|
| retail archive moved to the end of the image, header repointed | loads |
| sections re-laid out at 0x100 alignment | loads |
| core data recompressed with wrench (3.5% smaller than retail) | loads |
| class blob and texture inserted below +0x7C, offsets shifted | loads |
| palette and GS RAM list entry added, texture entry added (tables moved) | loads |
| moby class table moved to the end of the index, even unchanged | hangs |
| class blob placed after the gadget blobs (past +0x7C) | hangs |
| moby class table grown in place, later tables moved down | loads, boots work |

So: the moby class table must stay right after the core index header; the
class blobs must sit in the resident part of the core, below +0x7C (wrench's
scene_view_size); the texture and upload tables may move. The edition's
compressor (installer/core/wad.c) packs core data about 12% tighter than
retail, which leaves room for the additions with every archive still smaller
than retail's.

## x2: the Charge Boots posed from Ratchet's leg (2026-10-18) — fixed, verified in PCSX2

**The owner's report.** Worn, R&C2's Charge
Boots tipped with Ratchet's shin and their soles went through the floor,
where the Magneboots and Grindboots stay flat. Two causes, both needed:

- *The game poses only two boots.* A worn boot is two item mobys (one per
  foot) placed at Ratchet's knee each frame. The item updater
  (`func_L00_0020FC18`) asks three predicates of each slot's item, and the
  boots one (`func_L00_0020DBD8`: `item - 0x1C < 2`, the Magneboots or the
  Grindboots) sends each boot moby through the pose builder
  (`func_L00_00209940`), which writes Ratchet's leg (his class's joint
  lists 2 and 3: knee, ankle, heel, ball, toe) into a per-boot frame
  buffer the moby then plays (`0x17D100`/`0x17D200` in level 8, the moby's
  frame pointers at + 0x68/+ 0x6C). Item 36 failed the test, so the
  Charge Boots played their class's own static frame (all bind pose) and
  were drawn rigid on the knee whatever their skin: measured in PCSX2,
  the boot mobys' frame pointers pointed into the class, the Magneboots'
  at the buffers; and a test image binding the whole boot to the toe
  joint looked exactly the same. The predicate's `slot_item` call
  (`func_L00_0020DBD8 + 8`) now goes to `ee_boots_pose_item_hook`
  (`src/charge_boots.c`), which answers 36 as the Magneboots for that
  test only (the predicate has no other caller).
- *Their skin hangs the shoe on the knee.* The boot classes' five joints
  are those five leg joints. R&C1's Magneboots and Grindboots, and R&C2's
  own Magneboots, put the shoe on joint 1 (the ankle) and only the cuff
  on joint 0 (the knee); R&C2's Charge Boots hang the whole boot, sole
  included, on joint 0 (R&C2 shows them only during a charge). `mobyconvert
  --rebind 0 1 -950 -1250` (the edition's wrench fork, `tools/gen_boots.py`)
  moves the skin below the ankle to joint 1: vertices on joint 0 alone
  below z -1100 (boot units; the knee is the origin, the ankle at -1335,
  the ground at -1905) load joint 1 (one more matrix transfer per packet,
  into a VU0 address no vertex uses), the knee/ankle two-way blends are
  re-weighted from all knee at -950 to all ankle at -1250, about where
  the Magneboots blend, and the metal (shine) packets, which name their
  joints directly, get the same. Vertex order (the VU1 slots) is kept.

Verified in PCSX2 (Batalia, the owner's save): with both, the Charge
Boots' frame pointers point at the leg buffers like the Magneboots', and
side views of idle and crouch show the soles flat on the floor with the
cuff following the shin, as the Magneboots do.

## x2: the Charge Boots dash, Going Commando's, on R1's double tap (2026-10-18)

**What R&C2 does.** Read from SCUS_972.68's Oozla program. The Charge Boots
are hero state 0x7B. Its input handler (`0x2C1A70`) ends with the very
block R&C1's ends with for the Thruster-Pack (NTSC decomp
`hero_set_state.c`, the end of `FUN_L01_00240ed8`; level 1 PAL `0x241F50`):
when nothing changed state this frame, R1 pressed and held (pad + 0x1A0 /
+ 0x1A4, bit 8) within 30 frames of the previous press, in control mode 0,
1 or 12, or 2 or 4 on the ground, enters the state. R&C1 tests the
Thruster-Pack on the back (`slot_item(3) == 3`) and enters its hover, 0x81;
R&C2 tests the Charge Boots owned and worn (`0x1A7B2E`, `0x1A739C == 0x36`)
and enters 0x7B (`0x2C23D0`), skipping the two look states. The dash
itself took the Thruster-Pack's kit: the hover spring at ground + 0.17, the
looping sound in hero sound slot 4, the same entry fields.

- **Entry** (set_state case, `0x2BF200`): control mode 0x1C (the dash's
  own; no action reads it), fidget timer 0x68, velocity = this frame's
  displacement, animation 0x8B with an immediate blend. R&C2 also puts its
  Charge Boots item in the foot slot for the dash only.
- **Movement** (`0x2BC338`): loop sound 0xD; target speed 0.1917 per frame
  (11.5 u/s), 0.5 (30 u/s) for the first 60 frames with a tenth of the
  steering; steering = smoothed stick x (0.17 per frame) x 0.02036 x stick
  magnitude past 0.2; speed_step 1/36 up, 1/240 down; set_planar_vel along
  the facing; pos.z sprung to ground + 0.17 (0.04, 0.3, 0.125); the
  mobies in a 0.57 sphere three frames ahead of the body centre collected
  without a hit (`0x2D68B8`, mask 0), and a hit of 1 (flags 0x10000,
  pushed along seven frames of travel, `0x312330`) sent only to those
  `0x315368` accepts: classes 500 to 540, R&C2's crates. The charge breaks
  crates and harms nothing else; a lean from the turn in the hero's ease
  table (whole body roll, upper body twist).
- **Contact, in the edition** (the owner's rule, 2026-10-18): crates break
  as in R&C2, and an enemy ends the dash in a bonk, unhurt. R&C1's crates
  are class type 9 (class + 0x46: bolt, nanotech, metal, explosive and ammo
  crates, a breakable pipe and box), its enemies class type 5 (the
  creatures the game's targeting knows: 98 classes across the levels).
  `charge_contact` collects the sphere without a hit (the result list, a
  null-terminated list of moby pointers, `collect_list` per level from
  `tools/gen_charge.py`); any enemy in it sets the wall bonk (0x7A, a
  state of every level); otherwise, with a crate in it, it collects again
  with R&C2's hit while every other moby there has its hittable flag
  (moby + 0x34, bit 0x4000, which the hit pass tests) cleared for the call.
  The first port sent the hit to everything hittable in the sphere, which
  hurt enemies.
- **Update** (`0x2C4BD8`): R1 let go after 61 frames, or the surface flag
  hero + 0x348, ends it in STOP with the skid (animation 6 from frame 4)
  and STOP's jump/crouch tests held off 30 frames (R1 is still down); a
  wall (the collision's wall flag and the frame's movement under 3/4 of
  the velocity) gives the wall bonk, 0x77 (R&C1's 0x7A: same animation
  0x29, same 9 u/s rebound). Every frame two sprites at each ankle
  (Ratchet's joint lists 22 and 23, his ankle chains; both games' Ratchet
  carry the same 111-joint skeleton and lists), blue `20 80 FF 40` and cyan
  `00 FF FF 20`: the boots' jets.
- **Camera** (the hero camera pass, `0x4256E0`, the block at `0x425ED0`):
  every frame of the dash, lateral spring 0.04/0.2 (`0x427D80`), turn
  toward Ratchet's facing (his moby's matrix row 0) with strength pi/4 and
  no limit (`0x428110`), distance 3 at rate 0.003 (`0x427C18(0, ..)`) and
  the flag at camera + 0x246 (`0x427E10`). Measured in R&C2 (the owner's
  Oozla state, the dash forced and held, Ratchet turned 180 degrees
  mid-dash): the camera is 168 degrees off his facing, then 97 after 0.2 s,
  29 after 0.4 s and behind him after 0.6 s.

**The port** (`src/charge_dash.c`, `src/charge_hooks.s`). The dash is R&C1
hero state 0x48. R&C2's number, 0x7B, was the first choice, free in
Batalia, but it is a state of R&C1's own in 11 level builds (0, 2, 4, 5,
7, 9, 10, 13, 15, 17, 18): `hero_set_state` and the movement function have
its case there (in level 0 a stun: control mode 0x19, animation 0x71,
Ratchet stopped) and 13 levels enter it, so the dash failed in those
levels (the owner's report, Veldin 1). 0x48 is the state that no level's
state switch handles (the 130- and 131-entry switches of `hero_set_state`,
the movement function and the update, read with each switch's own default
from its bound check, all 19 levels), that no code enters
(`hero_set_state(0x48, ..)` nowhere) and that no code compares the hero
state with (levels and boot executable); `hero_set_state` takes it with
bookkeeping only. Three calls per level are hooked, found by
`tools/gen_charge.py` in each level's own program:

- the input handler's `slot_item(3)` (the one whose block enters 0x81 and
  reloads the window with `scale(0x1E)`; 13 places test the pack in level 0)
  goes to `ee_charge_trigger_hook`. Without the Charge Boots worn
  (`D_00141760[1] != 36`) it is the game's call. With them it runs R&C2's
  block and answers "no Thruster-Pack", so the R1 double tap is the boots'
  even with the pack on the back (the owner's rule: the boots win);
- the one call of the per-state movement function (the function holding
  the 0x83-entry movement table) goes to `ee_charge_move_hook`, which, in
  the dash's state, runs R&C2's update and movement in R&C1's terms and
  then the game's function (a no-op for 0x48 but for its bookkeeping);
- the follow camera overrides' (`func_L00_002E74B0`) one call of
  `collect_mobies_in_sphere`, made every frame just before the overrides'
  Thruster-Pack block (R&C2's charge block sits next to its own), goes to
  `ee_charge_camera_hook`: the game's call, then, during the dash, R&C2's
  camera block. R&C1's follow camera has R&C2's helpers, the same code
  with the camera's fields 0x20 to 0x30 lower: `func_L00_002E9A40`
  (lateral spring), `func_L00_002E9DC8` (turn toward a direction; its
  inner routine `func_L00_002E9B60` is R&C2's `0x427EA0`),
  `func_L00_002E9900` (distance) and `func_L00_002E9AD0` (+ 0x226). The
  trampoline passes the return address in `$8`, the fifth integer
  argument, so the call's four arguments and its float pass through.

R&C1 has every primitive under its own name: `stick_target`, `speed_step`,
`set_planar_vel` (the full velocity, slope included, as R&C2's),
the spring the Thruster-Pack hovers with (`func_L00_0025C918`),
`hero_loop_sound`, `make_hit_descriptor` + `collect_mobies_in_sphere` (the
hero's slams use them), `build_moby_bone_transform` and particle type 27's
spawner (`func_L00_0026EBC0`). R&C2's per-frame
constants become R&C1's frame_time units, as R&C1 writes its own (speeds x
60 x frame_time, accelerations x 3600 x frame_time², frame counts through
the level's `scale_game_frames`, the block's own call). Field map: R&C2
hero + 0x1B0/0x1B4 = R&C1 target/ground speed + 0x190/0x194, + 0x1B8 =
state timer + 0x198, + 0xF0/0x110 = velocity/displacement + 0xE0/0x100,
+ 0xE0 = body centre + 0xD0, + 0x287 = wall flag + 0x257, + 0x318 = ground
z + 0x2D8, + 0x340 = grounded frames + 0x300, + 0x348 = + 0x308, + 0x1E0 =
STOP's hold-off + 0x1C4, + 0x1FB0 = stick x + 0x1D20, + 0x24B8 = stick
magnitude + 0x229C.

Where R&C1 lacks a piece: the loop sound is the Thruster-Pack's jet
(Ratchet's sound 0x12; R&C2's 0xD is not on the R&C1 disc). The jets are
R&C1's own particles, the engine R&C2's grew from (OpenRAC's
`docs/engine/systems/PARTICLES.md`):
R&C2's are its particle type 0x4A (spawner `0x331FC8`, update `0x332130`,
records at `0x1A7CA0`/`0x1A7CB0`), an additive sprite with particle
texture 12, a faint grey cloud. The spawner keeps it as an offset in its
owner's frame (the moby's matrix rows at + 0xC0, position at + 0x10) with
a velocity in that frame, (-1/12, 0, 0) a frame: backwards, along -x, the
facing being row 0. Each frame the update damps the velocity by 2% and
adds it to the offset, places the sprite from Ratchet's frame (so the jets
blow out behind the heels and turn with him), turns it 1/256, grows it
from 70 000 to 170 000 (blue) and 45 000 to 135 000 (cyan) in 1/210 000
unit, and moves its colour from birth to death (blue `20 80 FF 40` to
`00 60 CF 00`, cyan `00 FF FF 20` to `00 80 00 00`) over 25 and 15
frames. R&C1 has the texture: index 12 is the first frame of its cloud
types 4, 11, 13, 18, 23 and 28 in every level, pixel for pixel R&C2's
(R&C2 kept the slot). Its type 27 (spawner `func_L00_0026EBC0`, update
`func_L00_0026ECA0`, both in every level) is the same kind of sprite,
additive, fading its alpha linearly as R&C2's does, but moving by a fixed
step a frame and keeping its size, colour and angle. The dash spawns type
27 and gives it texture 12 from type 4's frame list (the frame-list table
found per level by `tools/gen_charge.py`, `part_frames`, from the type 27
spawner's own load); `jets_age` does the rest of R&C2's update every frame
on the sprites the dash spawned (128 tracked, each checked to be the same
record still: type 27, alive, its lifetime and last colour). R&C2 places
the sprites after the hero has moved; the dash runs before, so each
record's step is Ratchet's last one and type 27's update adds it. R&C2's
update rides only while the game-mode word `0x1A8F40` is 0 (otherwise it
moves the sprite in the world); it reads 4 in the owner's Oozla state at
rest and 0 during a dash, and measured live mid-dash R&C2's sprites sit
0.60 to 1.6 behind the ankles at + 0.46 height, + 0.10 / - 0.08 aside,
and keep those offsets through a 90-degree turn: rigid, as the port's
(0.63 to 2.0, the same height and sides). A first
port drew the jets with `spawn_glow_particle` (`func_L00_002ADBB0`), which
spawns a 3D moby (class 112, random orientation), not a sprite: it read as
blue bubbles. The animation is R&C2's own: sequence 0x8B
(15 frames) expanded by `common/rac2_anim.py` into
`build/modseg/gen_anim_charge.c` and installed in slot 141 of Ratchet's
class, as the strafe's backpedal is in 140.

**Verified in PCSX2** (Batalia, the owner's save, which wears the Charge
Boots and the Thruster-Pack): the double tap enters the dash (state 0x7B
at the time, 0x48 since) in control mode 0x1C with animation slot 141; ground speed reaches 0.6 per PAL frame (30
u/s) and settles toward 0.23 (11.5 u/s) after the first second; the
movement step caps the actual displacement at the collision radius minus
0.02 (0.43 per frame, 21.5 u/s at 50 Hz), as R&C2's does at 60 Hz;
steering is a tenth for the first second, then about 1.2 rad/s at full
stick; letting go of R1 skids to STOP; running into a railing bonks
(0x7A); with the Grindboots worn instead, the double tap enters the
Thruster-Pack hover as in retail. Not tested in game: hitting an enemy
with the charge.

**R2 too (2026-11-21).** Retail crouches on R1 or R2 (bits 0xA), and so
does everything built on crouch, but the dash took R&C2's R1-only test, so
in Classic with Strafing off R2's double tap did nothing. The double tap
and the hold now test the game's R1 and R2 bits, crouch's buttons
(`PAD_CHARGE`, src/charge_dash.c). What reaches those bits already follows
the Controls page: with Strafing on, src/strafe.c takes R2 out of the pad
in play, and Future gives the R1 bit for physical R2 and never sets the R2
bit. Tested in PCSX2 on a Challenge Mode save (Novalis; the cheat byte
written over PINE, the boots worn through the boots slot's pending item):
Classic, Strafing off: R1 and R2 both dash; Classic, Strafing on: R1
dashes, R2 strafes; Future: R2 dashes, R1 does not.

## x2: the Charge Boots cheat, the pause freeze and Veldin 1 (2026-10-18) — verified in PCSX2, awaiting owner test

**The pause freeze (owner's report).** Pausing mid-dash froze the game when
it resumed. Ratchet's class keeps 162 sequence slots; slots 134 and up are
the pause menu's: it raises the class's count (class + 0xC) from 134 to 162
while open and empties them when it closes (measured: count 134, 162, 134;
slots 131-161 zero after). The dash's sequence (slot 141) and the strafe's
backpedal (slot 140) live there, so Ratchet resumed playing an empty slot
and the boots' pose (the item updater's `func_L00_00209940`, NTSC decomp
`pack_pose`) waited forever in the animation evaluator (`func_L00_00255B90`
spinning on scratchpad `0x700035F0`; found from a savestate's registers, PC
`0x26ABA8`, and the stack's return addresses). Every one of Ratchet's ids
0-133 is used by some level (the levels' `ratchet_seqs`), so no lower slot
is free. The mode-0 frame's call of `MobyFreeSlotBookkeeping`
(`func_L00_00299250 + 0x6D4`, every level, just before the moby pass and the
hero update) now goes to `ee_frame_start_hook`, which puts slot 141 or 140
back whenever Ratchet's moby plays it (+ 0x52/+ 0x53) and it is empty.
Verified: charge, pause, unpause; the dash goes on. Pausing mid-backpedal
(tested by the strafe work's session on the same image, twice, once through
the Weapons page with its animated Ratchet): no hang, the count 134, 162,
134, and the backpedal playing from slot 140 after the resume.

**Veldin 1 (owner's report).** The dash never started on Veldin's first
visit. The edition's trigger kept a test of R&C1's Thruster-Pack block,
hero + 0x22D8 == 0; that halfword is the game's "no Clank on the back" (read
by `HeroItemsCreate` and the Clank jumps, written by no level code, 1 on
Veldin 1 before Clank), and the boots need no Clank. The test is gone.
Verified on Veldin 1 (loaded from the owner's save through the game's own
level request, `func_0022F4A0`'s globals): the double tap dashes with the
flag still 1.

**The cheat (owner's decision, 2026-10-18: post-game only, a permanent
unlock).** The Charge Boots are locked until the move sequence below is
done after the game has been beaten, then owned for good in that save. It
uses the game's own cheat detector (`func_L00_00207418`; NTSC decomp
`FUN_L00_00206e00`), which only runs when the game has been beaten
(0x15EF20, the challenge count, or 0x15EFA0). It records a move id 15 ticks
into a move (60 for a held crouch or glide) in a 16-entry ring at hero +
0x21C4, compares the ring's tail with 12 zero-terminated sequences of 16
bytes (a per-level table in the level's data, `cheat_table` from
`tools/gen_charge.py`), and on a match toggles `gCheats[i]` (0x15EEB0 + i,
saved with the file), sets 0x15EEC0 + i and shows the cheat banner. Retail
fills entries 0-4, 6 and 7 (entry 0, `1 2 3 3 4 5 4 6`, is Big Head
Ratchet: side flip left, side flip right, back flip twice, Comet-Strike,
double jump, Comet-Strike, Hyper-Strike; ids 1/2 side flips (swapped in the
mirrored mode), 3 back flip, 4 Comet-Strike, 5 double jump, 6 Hyper-Strike,
7 crouch held a second, 8 a second of glide, 9 wall jump, 10 long jump,
12-14 the wrench combo's hits). The edition writes entry 8: **crouch for a
second, back flip, back flip, Comet-Strike, Hyper-Strike, Hyper-Strike**
(`7 3 3 4 6 6`; no retail sequence ends it or is ended by it).
`gCheats[8]` (`EE_CHEAT_CHARGE_BOOTS`, 0x15EEB8) is the unlock; byte 11 stays
the quick select pause setting. Each frame `ee_charge_boots_frame` owns the
boots when it is set, and otherwise takes them away (not owned, the
equipped slot cleared, and 0x26, `hero_switch_item`'s "no item", made
pending if Ratchet wears them: saves from earlier builds own and wear
them). Once set, `ee_charge_cheat_frame` blanks entry 8 of the loaded
level's table at the start of every frame, so the sequence cannot switch
the cheat off again, and the detector's `queue_dialogue_message` call (`banner_site`)
goes to `ee_charge_banner_hook`, which shows the edition's text 0x5409,
"Charge Boots unlocked", for the unlock instead of the generic cheat-on
banner. Verified (the owner's Novalis save, the detector's gate set in RAM
as a beaten game sets it): locked on load (item gone, boots taken off);
the six moves recorded as `7 3 3 4 6 6`; then `gCheats[8]` 1, the boots
owned, entry 8 blanked and the banner reading "Charge Boots unlocked". A
back flip by pad needs the direction pressed with Cross while crouched
(`HeroCrouchJumps` wants a fresh direction press); the stick held alone
gives a high jump.

## x2: the Charge Boots on the Cheats page; Challenge Mode only (2026-10-18) — verified in PCSX2, awaiting owner test

**Owner's requests.** Once unlocked, the Charge Boots should be listed on the
Goodies Cheats page and switch on and off there. The cheat must not unlock
outside Challenge Mode (the previous round's test had written the gate's
flag into RAM on a save that is not in Challenge Mode).

**The page.** Goodies > Cheats is a toggle list (level 0's widget at
`0x1B8098`). Its "enter" callback (widget + 8) is the row builder
`func_0021B138` (NTSC decomp `rebuild_configured_text_label_list`), which
writes a row {name, &gCheats[id], "on", "off", 0} for each seen cheat of its
id list {1, 3, 0, 7, 4, 6, 2} into the widget's list (widget + 0x34, 13 rows
of 0x14 bytes) and ends it with a zero name; Cross flips the byte the row
points at. The page has no other per-row table (its other widgets are the
title and the button prompts). Each level's callback slot (one data word,
`cheats_enter` from `tools/gen_charge.py`, which checks it is the only word
holding the builder's address) now holds a stub `ee_cheats_enter_NN`
(src/charge_hooks.s; a callback reached through a pointer has no call site
to name the level, so each stub passes its own), and `ee_cheats_enter_c`
runs the builder and then, once the cheat has been seen, appends {0x5406
"Charge Boots", &gCheats[8], "on", "off", 0}. 19 words.

**Toggle and unlock split.** `gCheats[8]` (0x15EEB8) is now the switch:
`ee_charge_boots_frame` owns the boots while it is 1 and takes them away
while it is 0 (as when locked). The unlock is the detector's own seen byte
for entry 8, 0x15EEC8, saved with the file like the retail cheats': it lists
the row, keeps entry 8 of the loaded level's sequence table blanked (so only
the page switches the boots off) and picks the "Charge Boots unlocked"
banner. Saves that unlocked the boots on the previous build have both bytes
set, so they get the row with the boots on.

**Challenge Mode only.** The detector returns before recording any move
unless 0x15EFA0 or 0x15EF20 is set (NTSC decomp `if (D_0015EEA0 == 0 &&
D_0015EE20 == 0) return;`, PAL + 0x100). 0x15EF20 is the completion count,
the "R 1" badge on the Load Game list; 0x15EFA0 is set when a beaten game
continues into Challenge Mode (NTSC `process_global_state_flags`). Both are
Challenge Mode, so the game's own gate already confines the cheat to it and
the edition adds none; nothing in the edition writes either flag.

**Verified in PCSX2 (this build, no RAM writes unless said).**
- Slot 1, Novalis, not Challenge Mode (both flags 0): the six moves leave
  the detector's ring empty; the boots stay locked.
- Slot 4, Batalia, Challenge Mode (0x15EF20 = 1): the sequence entered by
  hand in the emulator window (the scripted attempt's ring index was reset
  mid-sequence, cause not found) left the ring reading `7 3 3 4 6 6` and the
  boots unlocked (gCheats[8] 1, seen 1, owned); then switched off on the
  page: gCheats[8] 0, the boots no longer owned.
- The page itself (Novalis with 0x15EFA0 written in RAM, the earlier run
  of this build): the row reads "Charge Boots ... on"; Cross shows "off",
  gCheats[8] 0, and back in the game the boots are no longer owned.
  Switching back on was not separately exercised; it is the same frame code
  that gives the boots on the unlock.

## x2: the Cheats page toggle shows at once; the retail banner (2026-10-18) — verified in PCSX2, awaiting owner test

**Owner's reports.** Switching the Charge Boots on the Cheats page did not
change the Gadgets page until the game had been unpaused and paused again.
And the unlock should show "Cheat Enabled" like every other cheat.

**The Gadgets page.** The grid reads the owned flags as it draws (a kind-0
cell is drawn only while 0x13D5C8[id] is set; `draw_menu_item_grid` in the
NTSC decomp) and marks and equips from the menu's own equipped array (menu
state + 0x30, NTSC `menu_system.equipped`), which the menu hands to the hero
when it closes: equipped in the menu, the boots read 36 there while the
hero's array at 0x141760 still held 28. The edition synced the boots with
`gCheats[8]` only from the HUD update hook, which does not run while
paused. Now the Cheats widget's "update" callback (widget + 0,
`func_00221E60`, the option list's update, which flips a row's flag on
Cross; gen_charge's `cheats_update_slot`, checked to hold it in every
level) goes through a per-level stub `ee_cheats_update_NN` as well, and
`ee_cheats_update_c` runs it and then `sync_ownership`, the gameplay
frame's sync, which now also clears the menu's boots slot when it holds the
Charge Boots and they are switched off. 19 words.

**The banner.** The detector's queue_dialogue_message hook and text 0x5409 are gone (19
words fewer); the detector shows its own 0x4FBE, "Cheat Enabled", as for
every cheat.

**Verified in PCSX2 (slot 4, Batalia, Challenge Mode, no RAM writes).**
- The sequence unlocked the boots; the banner read "Cheat Enabled".
- In one pause: Gadgets showed the third boots cell; equipped there (menu
  slot 36); Cheats, off; Gadgets: the cell empty, the preview without
  boots, menu slot 0; Cheats, on; Gadgets: the cell back.
- Worn in the game (hero boots 36), paused, switched off; Gadgets: the cell
  empty at once; unpaused: the boots slot 0, nothing pending.
- At that save's start two back flips reset the detector's ring before the
  Comet-Strike (twice, by script; cause not looked into); walked forward
  first, the sequence registers.

## x5: the quick second strafe flip (2026-10-18), awaiting owner test

**Owner's report.** A quick follow-up side flip while strafing often came
out as a boosted plain side jump, which (unlike a flip) takes a double jump.

**What R&C2 does, measured in R&C2.** The owner's Oozla savestate,
driven through PINE: the pad parse's report pointer (Oozla `0x324F60`,
`daddu $a1, $sp, $zero`) redirected to a buffer at `0xF0000` (free in the
state), so the game parses a report the script writes, R2 and the stick
held. A strafe side flip is state 0xB; it lands after 57 frames and is in
RUN the next frame.
- Cross after the landing: another flip (the RUN update calls the
  jump-press handler `0x2C2420` with crouch_jumps_only, and its strafe rule
  flips).
- Cross in the last 8 frames before the landing (pressed at flip frames 49
  and 52): a plain jump (state 7) on landing. The jump family's landing
  branch (`0x2C6A04`: not on slip ground, hold-off `+ 0x1E0` clear, Cross
  within 8 frames, air frames under 4, then RUN_JUMP when fast and facing
  the heading, else JUMP) has no strafe test, in R&C2 as in R&C1 (NTSC
  `00242930.c`, the jump-family case, `hero.unk418 != 0`). Cross again 12
  frames into that jump is a double jump (state 0xE).
- Cross 12 frames before the landing: dropped (out of the window).
- Speeds, per frame at 60 Hz: flip 0.083 (5 u/s); the plain jump 0.083
  rising to 0.099 (the run speed); the double jump 0.083.

**What the edition did.** The same states at the same moments: the flip
lands after 43 PAL frames, Cross after the landing flips again, Cross 5
frames before it jumps (state 7) and Cross again double jumps. But the
plain jump left at 0.208 per PAL frame (10.4 u/s, against R&C2's 5 to 6)
and the RUN after a landing started with a one-frame spike to 0.218.

**Cause.** R&C2's strafe flip path keeps the ground speed at `hero +
0x174` (`0x2B765C`), which is R&C1's `motion + 0x164`: R&C2's jump-family
entry takes the take-off speed from it (`0x2C0714`: `+ 0x4D8 = + 0x174`
when above 1.5/60) as R&C1's does (NTSC `hero_set_state.c`: `unk454 =
motion.unk164` when above frame_time * 1.5), and R&C1's own air states
write `ground_speed = motion.unk164` (NTSC `00233de0.c`, states 10 and
0x11). The port copied `motion + 0x160` (speed_xy), which eases toward the
run target all through the flip: frame by frame it rose from 0.15 to 0.22
by the landing, while the flip travelled at 0.10. The landing jump (and
the RUN after a landing) start from the ground speed.

**Fix.** `ee_flip_approach_c` (`src/strafe.c`) copies `motion + 0x164`.
The landing-jump rule stays the game's: a press in the last frames of a
flip is a plain jump in R&C2 too.

**Verified in PCSX2** (the owner's Batalia save, a clean `pack.sh --quick`
build, the mod segment's debug pad over PINE; the hook in RAM reads `hero +
0x164`): a strafe flip right lands after 42 frames into RUN at 0.10 rising
to 0.114 (was a spike to 0.218); Cross at flip frame 38 (5 before the
landing) and at frame 41: a plain jump (state 7) at 0.10 rising to 0.114,
the run speed (was 0.208), and Cross 12 frames into it a double jump
(state 0xE); Cross on the first RUN frame after the landing: the next flip
(state 0xB), as before. Per second that is close to R&C2's: its plain
jump goes from 5 to 6 u/s, the edition's from 5 to 5.7.

**Not changed (retail R&C1).** A double jump over a moby floor (hero +
0x30A, set by the ground probe when the ground below is a moby: it found
one under that trial's landing spot on the Batalia bridge) has its air
target capped at frame_time (0.02 a frame) by air control (`air_accel`,
level 1 `func_L01_00234970`: state 0xE with + 0x30A set); the same double
jump over plain ground keeps 0.07, strafing or not. One trial's double
jump fell to 0.02 for that reason alone (measured: + 0x30A = 1 there, 0
where it kept its speed).

## x5: a press at the landing flips while strafing (2026-10-18) — reverted the same day (next entry)

**Owner's request.** With the trigger and the stick held to the side,
Cross pressed the moment a side flip lands gave a plain side jump; it
should be the next flip. Plain strafe jumps (taken with the stick centred
or forward, steered sideways in the air) stay as they are.

**R&C2.** The plain jump there is R&C2's own (measured, see the previous
x5 entry): its jump family's landing branch (`0x2C6A04`) has no strafe
rule, so this is a deliberate change of the owner's. Everything the change
uses is R&C2's: the flip rule of its jump-press handler (`0x2C2498`:
strafing, stick past 0.9, any class but forward, state 0xB) and its strafe
stick classes. While strafing, R&C2's stick routine (Oozla
`0x2B4534`-`0x2B45D4`) classifies `fast_arc_tan(x, y)` of the raw stick
vector (hero + 0x1FB0; R&C1's + 0x1D20) against pi/2 (back), 0 (right) and
pi (left), 45 degrees either side, into hero + 0x1457, which its flip
classifier returns while strafing (`0x2BEA78`); the same pass sets its
backpedal flag (+ 0x1456) for class 3 past 0.15, the edition's existing
rule.

**The port** (`src/strafe.c`). The landing jump's two requests (JUMP and
RUN_JUMP; level 0 `0x22FA70`-`0x22FB34`) reach `hero_set_state` through the
shared tail the strafe stop already hooks (`stop_site`, level 0
`0x23246C`, all 19 levels from `tools/gen_hero.py`), so `ee_stop_c` takes
them: a JUMP or RUN_JUMP request from a landed (hero + 0x418) jump-family
state goes through the jump-press hook's flip rule first. The flip entry is
one helper for both paths. R&C1's flip entry already handles this case: from
an airborne control mode (4) it starts the animation at frame 1 with a
1-frame wind-up (`unk420 = scale_game_frames(1)`, NTSC `hero_set_state.c`)
instead of 4, the way its own crouch flips chain on landing. The stick
class now comes from the stick vector as R&C2's does; the first port
classified the move heading, which R&C1's flips freeze at their take-off
heading (`move_yaw = unk43C`), so it only held in RUN.

**Verified in PCSX2** (the owner's slot 1, Novalis; flips there land at
frame 47): with R2 and the stick held right, Cross at flip frames 42, 44
and 46 (5, 3 and 1 frames before the landing) starts the next right flip
(animation 0x1D, class 1) on the landing frame, which launches on its
frame 2 (vertical speed 0.245) and flies a full flip; left (0x1C, class 0)
and back (0x1F, class 3) the same. Unchanged: Cross after the landing
flips (from RUN); a strafe jump with the stick at 0.54 and a press before
its landing gives the plain landing jump (state 7); forward strafe jumps
are plain jumps; the backpedal plays (slot 140); without the trigger the
landing jump is the game's (RUN_JUMP, state 9).

## x5: the landing press back to R&C2's plain jump (2026-10-18), verified in PCSX2

**Owner's word.** "Lets have it back to how Going Commando had it": the
previous entry departs from R&C2, which the owner had remembered otherwise.
`ee_stop_c` (`src/strafe.c`) no longer takes the jump family's landing
requests; JUMP and RUN_JUMP from a landing reach `hero_set_state` as in
retail R&C1, which is R&C2's behaviour too (its landing branch, `0x2C6A04`,
has no strafe rule; measured there: a plain jump that can double jump).
Kept from the previous entry, because they are R&C2's: the flip's stick
class from the stick vector (Oozla `0x2B4534`, `0x2BEA78`), which the
jump-press hook uses for every strafe flip, and its one flip-entry helper.

**Verified in PCSX2** (the owner's slot 1, Novalis; a right flip's last
frame in state 0xB is 46): with R2 and the stick held right, Cross at flip
frames 42 to 46 gives the plain landing jump (state 7, animation 7) on the
landing, then the run, each sample read twice to rule out a torn read. With
the stick at 0.54, and without the trigger, the landing jumps are the
game's (states 7 and 9). The jump-press hook, which flips a press after the
landing, is untouched.

## x5: R&C2's gun arm over the backpedal (2026-10-18) — verified in PCSX2, awaiting owner test

**Owner's report.** Running backwards while strafing, Ratchet's arm
animates every held item like a glove or the wrench; R&C2 holds a trigger
weapon (Blaster, Pyrocitor, Devastator, RYNO...) differently there.

**What both games do.** While a trigger weapon is held, a per-frame
gun-arm manager (R&C1: NTSC `FUN_L00_0020dd20`, level 0
`func_L00_0020E3B8`, shared by all 19 levels; R&C2 Oozla `0x2AF820`) keeps
a layer over each arm the weapon takes (hero + 0xD00 the right arm,
+ 0xD04 the left; R&C2 + 0xE90 and + 0xE94). The weapon type (hero +
0x20AB) decides: 1 takes the right arm, 2 both, 0 (the gloves and the
wrench) none. A layer (`func_L00_00250060` on the arm's joint set)
animates in the arm's own class (moby classes 1 and 2: 20 joints, 23
sequences; layer + 0x18) and every frame plays the sequence Ratchet's body
plays, at the body's frame, through a mapper that is the identity
(`func_L00_0020DC50`, 0xFF meaning the moby's + 0xA5; R&C2 `0x2AEA88`).
The arm classes hold the gun-held arm for the body's first 23 sequences,
so the manager enables a layer channel only for a sequence below 0x17
(`sltiu v0, v0, 0x17`, twice). A disabled channel reads Ratchet's own
class at the mapped index, so the arm follows the body.

**R&C2, measured.** On the owner's Oozla state, the backpedal frozen at
frame 8, with a gun and with a glove: the same body sequence (0x14) and
frames; with the gun the layer holds the forearm up and the gun forward,
with the glove the arm swings. Compared frame by frame, R&C2's arm classes
match R&C1's in every sequence but two: 0x14, a 30-frame backpedal arm
where R&C1's is the 14-frame stop arm (R&C2's body 0x14 is the backpedal,
R&C1's the stop), and a 24th sequence (0x17, 50 frames). So R&C2 added the
backpedal arm, and its identity mapper lines it up with the body.

**The edition's gap.** Its backpedal is R&C2's body sequence installed in
Ratchet's class slot 140 (fourth increment), above 0x17: the channel was
off and every weapon swung like a glove.

**The port.**
- `common/rac2_anim.py emit-arm 0x14` (run by `tools/release.py`) reads
  sequence 0x14 of R&C2's arm classes 1 and 2 from its level 1 archive
  (index + 0x18: the class count and offset, 32-byte entries) and writes
  them as `ee_gunarm_seq_1` and `ee_gunarm_seq_2`
  (`build/modseg/gen_anim_arm.c`; 30 frames each, 5,280 and 6,240 bytes).
  R&C2 stores them unpacked in R&C1's frame layout, so they go in as they
  are.
- `src/gun_arm.c` installs them, on demand, as the arm classes' sequence
  0x17 (the table has room: entries 0x17 to 0x19 are free before the class
  data at + 0xB0), and its mapper sends body slot 140 there. Body sequence
  0x17 has to keep its channel off: it is the wrench combo's first hit
  (state 0x13 plays 0x17 + hit; NTSC `hero_set_state.c`). Mapped as itself
  it would now enable the backpedal arm, so it maps to an alias slot of
  Ratchet's class (142) that holds sequence 0x17's own pointer, and the
  disabled channel reads the swing from there. Every install checks the
  slot first and leaves one that holds something else. The pause menu's
  screens write some of Ratchet's slots 134-161 and zero the range on
  close; the alias goes back in when next needed. The manager compares the
  body's sequence, through an identity call, with the layer's mapped one;
  that call maps the same way.
- `tools/overlay_patch.py` (feature `strafe`) sends the manager's identity
  call (+ 0x29C) and its two mapper calls (+ 0x3E0, + 0x4F0) to
  `ee_arm_ident` and `ee_arm_map`, and makes its two tests (+ 0x478,
  + 0x5B8) `sltiu v0, v0, 0x18`. `tools/gen_hero.py` places the manager
  and the mapper from the catalogue in each level and checks every site's
  retail word, and for the calls the delay slot's load of the sequence,
  before naming it. Level 0: the identity call `0x20E654`, the mapper calls
  `0x20E798` and `0x20E8A8`, the tests `0x20E830` and `0x20E970`.

**Verified in PCSX2** (the owner's slot 1, Novalis; R2 with the stick held
back):
- Bomb Glove (type 0): no layer; the arm swings as before.
- Blaster (type 1): the right arm's layer plays sequence 0x17 (ours) with
  the channel on, at the body's frame (3 to 29 through the cycle). On
  screen the Blaster is held up and forward through the backpedal, where it
  swung at the hip before. Firing while backpedalling keeps the layer on
  that arm and the shots fly; a standing shot (body 56) is the game's.
- Pyrocitor and Devastator (type 2): both layers, each with its own
  class's arm; both weapons held up in both hands.
- Running forward (sequence 4), the stop (0x14) and the idle keep their
  own arm sequences.
- A wrench swing with a gun out (body 0x17): on the swing's first frame
  the layer maps to the alias (142) with the channel off, then the game
  frees the layers as the wrench comes out, as in retail.
- The pause menu mid-backpedal, and the Weapons screen (which wrote slot
  140 and zeroed 134-161 on close): the backpedal arm and the alias came
  back on their next use; no crash.

## q2: Quick select pages — verified in PCSX2 (2026-10-18), awaiting owner test

**What the player gets.** The quick-select ring has three pages. With the
ring open (Triangle held), R1 shows the next page and L1 the previous, in a
loop: page 1, R1, page 2, R1, page 3, R1, page 1; L1 goes the other way. L1
and R1 glyphs sit left and right of the ring. During play the ring
reopens on the page it was left on, across levels too, and that page is
what the pause menu's Quick Select tab shows first. A loaded game starts
on page 1, in the edition and in retail alike. On that tab, Square
switches between the three rings ("Page 1",
"Page 2", "Page 3" in the ring's centre) and the button box reads "[X]
Equip", "[square] Next ring", "[triangle] Exit" (the owner's "Switch
rings" does not fit the retail box, which clipped it to "Switch rin";
the owner chose a shorter label). A weapon may sit on
more than one page; within a page the game's own rule (one slot per item)
still applies. A newly acquired weapon takes the first empty slot of the
active page as in retail; when that page is full it goes to the next page,
then the previous. L1 and R1 do not reach the hero while the ring is open,
so a page flip is not also a crouch or a look.

**The game's ring.** HUD slot 3, shown by the hero's input handler
(`func_L00_0022A340` in level 0; `HeroStateTransitions` in others) with
`HudShow(3, 0, QuickSelectInit, QuickSelectUpdate, QuickSelectDraw, 0, 0)`
(`func_L00_00238478`, `func_L00_00238530`, `func_L00_00238C30`). Init
copies the eight saved item words `D_00141FA0` (save block 0xD, 0x20 bytes)
into the level's eight slot records (level data, `0x17DBC0` in level 0,
0x1C each: +0 icon id from the item table's record +0x38, +8..+0x14 the
d-pad neighbours, +0x18 item id) and sets the count `0x15FB48` = 8 and the
set pointer `0x15FB78` -> `gp-0x74E8`, a table of slot arrays indexed by
`gp-0x74F4` (0; Giant Clank's ring, `func_L00_002394A8`/`00239510`, has
its own four-slot array right after). Update: a 30-frame wait until the
stick is centred or the d-pad is pressed, then the stick (> 0.9 deflection,
angle -> slot, 0.2 hysteresis) or the d-pad neighbours pick slot +0x74; an
empty slot is skipped in the direction of travel; on Triangle's release the
slot's item becomes the hero's pending item (hero + 0x20B8; 0x18 sets hero
+ 0x1FF5 instead), the use statistics at `0x141948 + 0xA0` are bumped, and
the slot fades out over 8 frames (+0x70). Draw: a four-quadrant darkening
disc (icon 0xE934) over the 210x200 box whose origin `func_L00_00236400`
derives from the slot's anchor flags, the icons (helper
`func_L00_0023BAB8`: centred, natural size 32) on a circle of radius 74 x
1.05 about (origin + 105, + 100), the highlight box 0xE99C pulsing with
`0x15F6B0` mod 30, and the selected item's name (split at '-' or ' ' into
two lines) and ammo in the centre. Its constants are gp-relative level
data at two different offsets across the levels (`-0x74F4` in 17 levels,
`-0x74E4` in 5 and 16), which the edition does not read: the slot records
and the item table come from Init's own lui/addiu pairs
(`tools/modseg.py` LEVEL_DATA `qs_slots`, `item_table`). The pad's
unmasked words are what the ring reads: held `D_0013CA40 + 0x1C0`, pressed
`+0x1C4`; L1 is 0x4, R1 0x8, Square 0x80 (NTSC decomp `pad_state.h`).

**The pause tab.** The pause menu's tabs are Weapons, Gadgets, Quick
Select, Items, Help, Options (rows of the list at level 0 `0x1B2990`, 24
bytes apart). The Quick Select page (`0x1CF538` in the executable's data,
kind 5) has ten widgets; the ring's is `{update func_0021D7A0, draw
func_00221B58 (draw_pause_ring, NTSC decomp), enter func_0021D9C8, leave
func_0021DA60}`. Enter copies the eight words into the widget state (+0x30)
and puts the highlight (+0x50) on the first empty slot; leave copies the
state back; update steps the highlight with R1/L1, and on Cross takes the
item grid's item (the focused grid's `+0x3C` index into its `+0x48` rows
of 10 bytes, id at +6), removes it from any slot it already had, puts it in
the highlighted slot and advances. Draw puts the icons on a circle of
radius min(w, h)/2 - 40 about the widget's centre (+0x20/+0x24), with the
L1 and R1 glyphs (`lit.rodata 0x1603D8`/`0x1603E0`: codes 0x14, 0x15) at
the top corners. The button box is the widget `{draw func_0021C1B0, +0x30
0x4002, +0x34 -> rows}`, rows of 12 bytes `{s16 string id, ...}` ending in
0: `{0x4EEC "[X] Equip", 0x4EE0 "[triangle] Exit"}`. Font control codes:
0x10 Cross, 0x11 Circle, 0x12 Triangle, 0x13 Square, 0x14 L1, 0x15 R1,
0x18/0x19 the sticks (from the game's own strings).

**Where the pages are saved.** Retail code reads the eight words whole, as
item ids, so they cannot carry more (an edition save with packed bytes
would send a retail game's ring reading item records far past the table).
The save file is a header with the two block tables' total sizes
(`func_00209CE8` rejects any other) and id-tagged blocks (`D_001A05C0`, 47
global blocks of `{address, size, id}`; `D_001A08C0`, 11 per-level blocks
saved 20 times; `func_0020BAD8` sizes a table, `func_0020BD70` unpacks by
id), so a new block changes the file size and the retail game would refuse
the save. Instead the two stored pages and the page number live in the
saved statistics block `D_00141948` (save block 0x11, 0x120 bytes): a fixed
table of event counters `{u16 count (capped 0xFFFE), u16 time, u32 level
bits}` that nothing displays, every reader and writer of which (696
references across the executable and the 19 level programs, all by constant
offset) stays below `0x141A4D`. Its last three records, `0x141A50`-
`0x141A67`, hold the next page (8 bytes), the previous page (8) and the page
number (`EE_QS_PAGE_NEXT`, `EE_QS_PAGE_PREV`, `EE_QS_PAGE_INDEX` in
src/modseg.h). The active page stays in the eight words, so a retail game
keeps whatever page the save holds there for good: every save is written
on page 1 (`ee_save_c`, the edition's hook on memcard_MakeWholeSave's
callers, turns the pages to page 1 with `ee_qs_turn_to_page`, saves, and
turns them back), so the page number is 0 in every save. A retail game
loads such a save whole, shows page 1, and keeps and re-saves the other
two untouched; the edition loads retail saves with the two pages
empty. The new-game reset zeroes both blocks. The challenge-mode carry-over
(`func_00227DB0`: copies the ring and the items to the scratchpad, calls the
reset `func_00209DC0`, copies them back validated) resets the statistics,
so its reset call (`+ 0x140`, `EE_SITE_QS_CARRY`) goes through
`ee_qs_carry`, which keeps the 24 bytes across it. Items no longer owned
leave the stored pages whenever they are about to be shown.

**Code** (`src/quick_select_pages.c`, `src/qs_hooks.s`, `tools/gen_qs.py`,
feature `quick_select_pages` in `tools/overlay_patch.py`; all 19 levels):
- The HudShow call's update and draw arguments (the `lui`/`addiu` pairs
  into $7 and $8; `gen_qs.py` finds the one site per level by the three
  callbacks' addresses and the call) load `ee_qs_update` and `ee_qs_draw`.
  They learn the level from their return address (`src/qs_hooks.s`):
  HudUpdate (`func_L00_0023B610`) and HudDraw (`func_001FFFB8`) call the
  slot's callbacks from one `jalr` each, at + 0xFC and + 0x5C in all 19
  levels. Update: with Triangle held, R1 or L1 pressed rotates the
  pages (active <- next <- previous <- active, or the reverse) and refills
  the slot records as Init does; then the game's update runs. Draw: the
  game's draw, then the two glyphs at the box's left and right edges, the
  ring's own fade on their alpha. q3's "ring open" test now compares slot
  3's update callback with `ee_qs_update` (`ee_qs_ring_open`), and the pad
  hook (src/strafe.c) clears L1 and R1 from the masked words while it is.
- The pause tab's ring widget record (found in each level's data by its
  four callbacks) runs the level's stubs `ee_qs_pause_update_NN` /
  `ee_qs_pause_draw_NN` (a callback reached through data has no call site to
  name the level). The update wrapper flips the page on Square, writing the
  state back to the words as leave would and reloading it as enter does,
  with the slot-step sound (`func_0022ED80(1, 0x11, moby)`); the draw
  wrapper prints "Page N" (strings 0x540A-0x540C) centred after the game's
  draw. The button box widget is shared with the Weapons and Gadgets pages
  (each page record lists it), so the Quick Select page's entry for it, the
  one right after the ring widget's, goes to a per-level copy
  (`build/modseg/gen_qs.c`, `ee_qs_prompt_widget_NN`) whose row pointer is
  `ee_qs_prompts` (three rows; string 0x5409 "[square] Next ring"). A first
  build patched the shared widget's row pointer and Weapons showed "Next
  ring" too.
- In the acquisition function (`func_L00_002618D8`), the six words after
  the search for an empty slot (`+ 0x1EC`: the index test and the store into
  the active page) become a call to `ee_qs_autoslot`, which stores there or,
  with the page full, in the first empty slot of the next page, then the
  previous.

**Fix (2026-10-18): the ring froze Batalia.** The owner's Challenge Mode
save in Batalia froze when the ring was opened. The first build named the
level from the slot record's address, matched against the 19 levels' HUD
slot tables, but several levels put that table at the same address
(`0x17E4D0` in levels 6 and 8; also 0/7, 1/10/12/16, 2/15, 4/9, 11/18),
so in Batalia (level 8) the hooks took level 6 and called level 6's
QuickSelectUpdate and Draw addresses inside Batalia's program: slot 3 was
registered but never faded in, and the game hung. Novalis (level 1, the
first of its group) happened to work. The hooks now take the return
address, like the edition's other hooks; every hooked function's address
is unique per level (only two catalogue functions share one, neither
used). Verified on a copy of the owner's card: Batalia slot 4 (Challenge
Mode), the ring fades in with its L1/R1 prompts, R1/L1 turn pages, the
stick and release equip the Bomb Glove, the game runs on; then Novalis
slot 1 loaded from Batalia's pause menu, the ring and both pages as before.

**Verified in PCSX2** (the owner's slot 1, Novalis, a retail save, on a copy
of the memory card; the owner's card untouched):
- Loaded: page 1 = the save's eight weapons, pages 2 and 3 empty.
- Ring held: R1, R1 went to pages 2 and 3 (empty rings), L1, L1 back to
  page 1; the stored bytes rotated as designed each time. L1/R1 glyphs
  beside the box (the L1 glyph was clipped at the screen's left edge;
  now kept on screen).
- Pause > Quick Select: "Page 1" in the ring's centre; Square gave Page
  2, 3, 1; the prompt box listed the three rows. Bomb Glove and Pyrocitor
  equipped on page 2 while still on page 1.
- Back in game the ring opened on page 2 with those two; the stick to
  the Pyrocitor and release equipped it (0x141760 = 16).
- Bomb Glove put on page 3; saved to slot 1; the 24 bytes and the active
  page cleared in RAM over PINE (test only); slot 1 loaded: all three
  pages and the page number came back from the card.
Not yet run: a retail game loading an edition save (no scripted input on
the retail image; the owner's test), the new-weapon overflow to the next
page (needs a fresh weapon with a full page), Challenge Mode carry-over.

**Ghost rings (owner's stretch goal, 2026-10-18): built, then removed.**
Faint, shrunken copies of the neighbouring pages beside the ring (the next
page right, the previous left, five far-side icons each) were built and
tuned in PCSX2 (commits d0b0ce9, 0ff040b; there in git history if wanted
again). Two things learned: QuickSelectDraw puts slot i at i x 45 degrees -
180 + 90 (FastAddRots(a, pi/2), `func_001FA748`), so slot 0 is at the top
and the slots run clockwise; and the left ghost needs the ring moved right,
as the retail ring sits near the screen's left edge. The owner found the
result too busy and asked for the ring as it was, at its retail place.
**R1 prompt.** The plain ring keeps the owner's earlier note: R1 sits at box
x + 201, the same small gap (about 3 pixels) to the right-hand icon as the
clamped L1 leaves on the left (R1 had sat about 13 pixels out).

## Health display: the lower backing with Premium/Ultra Nanotech — fixed (2026-10-18); working per the owner

**Retail's bug.** HudHealthDraw (`func_L00_0023A1A0`, every level; decompiled
in OpenRAC's `src/overlays/shared/hud_00235960.c`) takes the orb positions
from a table chosen by the orb count (`gMaxNanotech`, `0x15EEA0`): 4 orbs in
one row (`D_0015F8D8`), 5 as 3 + 2 (`D_0017E560`) or 8 as 4 + 4
(`D_0017E578`), the second row at dy = 32 in both two-row tables. The backing
bar (icon 0x7580: caps and a stretched middle) is 32 px tall and drawn at
the row's y + `D_0015F8F0` (-16), centred on the orbs; the second bar is
offset from the first by `D_0015F8EC`, which is 16. So the second bar sat
16 px too high, half behind the first, and the lower orbs hung below it.
All 19 levels hold the same values (`D_0015F8EC` is `gp-0x7414`, or
`gp-0x7404` in levels 5 and 16); nothing else reads it.

**The patch.** `tools/overlay_patch.py` feature `health_backing` (default):
the delay-slot load of that offset (`lw $2, D_0015F8EC($gp)` at function +
0x2DC, after `beqz $19` that skips the second bar for 4 orbs) becomes
`addiu $2, $zero, 32`. One word per level, checked against the branch and
the load before patching.

**Verified in PCSX2** (owner's Mcd003 slot 1, Challenge Mode Novalis, max
nanotech 8; the display shown with L3, which the frame-start code
`func_L00_00299250` turns into HudShowHealth): with the retail word written
back over PINE the two bars overlap and the lower orbs sit half off theirs;
with the patch each bar is centred on its row. Then on Veldin 2 (level
18) with max nanotech and health set to 5 and to 4 over PINE (restored to
8, nothing saved): 5 orbs, retail leaves the lower orbs half off their bar
and the patch puts the bar behind the whole lower row; 4 orbs, one row and
one bar, identical either way (the second bar is skipped). The owner
confirmed the fix.

## Item preview: no flash of an unowned item on the Gadgets page — fixed (2026-10-18), awaiting owner test

**The bug.** The owner reported it: on the Gadgets page, moving the cursor
from an empty cell to an owned item showed the empty cell's item model for
one frame before the new preview loaded. It happened in Head Items, Foot
Items and when moving up or down between rows, never inside Hand Items or
Packs. Retail has the same flaw; the owner probably owns every hand item
and pack, so those rows never had an empty cell to leave. The preview
binding (`func_0021F238`; NTSC decomp `update_item_preview_binding`)
builds a preview moby for whatever cell is under the cursor, owned or not.
The draw (`func_0021F610`; NTSC `draw_available_item_preview_mobys`) hides
it by testing the owned flag (`D_0013D5C8`) of the cell under the cursor,
not of the moby's own item. The binding runs before the cursor moves in a
frame, so on the frame the cursor reaches an owned cell the old moby is
still there. The draw passes the owned test and shows the unowned item.
The binding replaces the moby on the next frame. The Weapons page uses the
same two routines.

**The patch.** `tools/overlay_patch.py` feature `item_preview` (default)
rewrites `func_0021F610` from +0x44 to +0x78 in all 19 levels (14 words,
same size, checked word for word against retail before patching; the
prologue, the cursor-cell lookup and the epilogue stay). The cursor test is
kept, so leaving an owned item for an unowned one is still hidden at once.
The primary moby then goes through `ee_preview_shown` (`src/item_preview.c`),
which returns it only when its own item (moby pvars + 0xC, which the binding
sets) is owned. Otherwise the draw returns 0, as retail does for an unowned
cell: nothing drawn and no blit. The secondary moby (two-part previews) is
drawn as before, only after the primary.

## q4: 16:9 (widescreen) — implemented (2026-10-19), verified in PCSX2, awaiting owner test

**Setting.** `EE_SETTING_WIDESCREEN` in src/modseg.h = `0x15EEBA`,
`gCheats[10]` (saved with the file, 0 in every retail save; see q3 for why
bytes 8-11 are free). A fourth row of the pause menu's Camera page,
"16:9 (widescreen)" (string 0x540D), on/off. The Camera page's list widget
(page +0x40) holds entries of six words `{label, value byte*, names[4]}` and
shows `names[*value]`, Cross cycling the value; `tools/gen_menu.py` copies
each level's three retail entries into the mod segment with the new one
appended (`{0x540D, &gCheats[10], "off", "on"}`) and the widget's +0x34 is
pointed at the copy. Rows are spaced `height / (rows + 1)`, so four fit the
retail panel. The frontend (title, main menu) is not patched and stays 4:3
(owner's choice); a save with the setting on comes up in 16:9.

**How 16:9 works on a PS2.** Anamorphically: the game still draws its
512-pixel-wide frame and the television (or PCSX2 at 16:9) shows it a third
wider. So the 3D view must show a third more to the sides, and every 2D
element must be drawn 3/4 as wide about the centre. Everything below is in
`src/widescreen.c` and `src/ws_hooks.s`, patched by the `widescreen` feature
of `tools/overlay_patch.py` (default build).

**The view (Hor+).** UpdateViewContext (`func_001F3140`) builds every
projection, frustum and culling constant from the view record's horizontal
field of view (+0xB0, 0.63 in play, 0.414 in some cinematics) and a vertical
one derived from it (+0xB4 = +0xB0 x 0.756 at 50 Hz, 0.775 at 60 Hz). Each
level's copy starts with `j ee_view_hook` / `addiu $at, $zero, LEVEL`, and
its read of +0xB0 for the vertical value (+0x68) reads +0xBC instead. For the
full-screen view (screen size = the resolution table's, `0x1519D0`; a render
to a texture has its own size and is left alone) the hook hands the function
+0xB0 x 4/3 with the unwidened value in +0xBC, and puts +0xB0 back after, so
nothing else ever sees the widened value and repeated calls cannot compound.
Going Commando's own 16:9 (`SCUS_972.68` 0x27ABC0) multiplies the vertical
value by 0.75 instead, which crops the top and bottom: departed from on
purpose (owner's request). Occlusion is per camera position, so the wider
view causes no pop-in (none seen).

**2D.** The HUD and text routines append DMA-tagged GIF packets (CNT tags,
VIF DIRECT, PACKED or register-list GIF) to the VIF1 chain through its
cursor (`D_00161000`, level-local; x in 12.4 around 2048). A bracketed draw
records the cursor before and after, and `chain_squeeze` walks what it wrote:
every XYZ2/XYZF2/XYZ3/XYZF3 x (packed, register list or A+D) goes to
`2048 + (x - 2048) x 3/4`, scissors likewise; a GIF tag whose vertices span
the whole screen (fades, tints) is left alone; REF'd data (shared) is never
touched. Bracketed: DrawWorld's HudDraw, draw_help and subtitles
(`func_001F3D78` + 0x4C0/0x4C8/0x4FC), the pause renderer's panel fills,
self-drawing panels, content quads and last pass, the vendor's monitor
quads and its HudDraw (`ee_ws_bracket`, which keeps stack arguments where
the callee expects them).

**The HUD.** The 13 HUD slots (level-local, 0x90 each) have fixed places and
anchor flags (+0x60: 1 top, 2 bottom, 4 left, 8 right; x at +0x50): 0
weapon/ammo top-left, 1 health top-centre, 2 bolts top-right, 3 quick select
left, 4 right-middle, 5-7 bottom row, 8-11 right, 12 centred (x 142). Around
HudDraw, left/right-anchored slots move out by a third of the half width
(85), so after the squeeze they sit as far from the 16:9 edges as from the
4:3 ones (the native port's rule); the quick-select ring moves half that.
Elements slide in and out from their anchored edge by their width + 20, so
the 4:3 edge maps exactly onto the 16:9 edge: the O2 gauge and the other
side meters leave and enter the screen as in retail.

**The pause menu.** Its panels are 14 mobys of class 0x472 in front of the
menu camera (the view keeps their shape). Each page plays a sequence per
panel that moves its root joint between a resting place (|y| <= 11983 on the
disc's data) and a parked one off to the side (|y| >= 15056; the 4:3 edge is
at 16904 at the panels' depth, the 16:9 edge at 22538), so in 16:9 parked
panels showed at the sides and slides stopped short. The renderer's panel
draw (`func_L00_002781D8` + 0xFC) draws from copies of the two key frames
with the root's y remapped: unchanged to 12500, stretched to the 16:9 edge up
to the 4:3 edge, moved out by the difference beyond (one copy pair per panel:
the walker queues frames and evaluates them later). The corners projected for
the panel's rectangle (+0x1EC) move by the same remap. That rectangle is
given back as the 4:3 picture would have it: the renderer lays each panel's
content out in a texture of the rectangle's size, and at 16:9 width the
Camera page's labels ran into their values. The fill and content quad are
then squeezed.

**The vendor.** The six monitor screens (VendorDrawScreens, `func_0023AA38`,
called at `func_L00_002A1540` + 0x3C4) are drawn with the 4:3 view and frame
transform (`func_001F2608`), both rebuilt widened after: the item monitor
draws its moby straight into the monitor's texture with the frame's
transform, which with the wide view put the item a third of the way to the
right. Their quads are squeezed; the other monitors' projections
(`func_L00_002A0F60` + 0x188) get the 4:3 rectangle like the pause panels.

**In-level movies.** Game mode 2 (cinematics) and 6 (a level's arrival and
departure) keep the original framing: the horizontal field drops back to the
original and black pillars cover the rest (DrawWorld's DoGifPaging after the
HUD block, + 0x520, draws them, over the world and under the fades). The
letterbox (bars growing to 24 lines over 24 frames, `D_0015F548`) is not
drawn in 16:9: the view zooms instead until the picture between the bars
fills the height (H / (H - 48)), with pillars for the original width; the
bars' growth carries the change (owner's choice: fill the height, nothing
beyond the original framing).

**Prerendered movies.** The player (Sony's ezmpeg design) uploads each
frame to a texture and draws it with a fixed packet in the core
(`0x151EF0`: TEST/TEX1/TEX0, then 16 sprite strips 32 pixels wide), REF'd
from the end of setImageTag's (`func_0023C5E0`) tag list. The level's call
(`func_0023E298` + 0xF8) goes to `ee_ws_movie_tag`, which points that REF at
a copy with the strips squeezed and two black sprites over the sides: 4:3
with bars, as on a 4:3 television. The frontend's movies are untouched.

**Verified in PCSX2** (16:9 aspect, a copy of the owner's card, nothing
saved): Novalis and Pokitaru gameplay (Hor+, HUD corners, quick-select ring,
weapon/ammo top-left, bolts top-right, health top-centre), the Novalis
arrival (pillarboxed), a letterboxed cutscene forced through the letterbox
request (zoomed to the height, pillarboxed), the pause menu (main, Options,
Camera with the new row, Sound, Load, Goodies, Cinematics, In-Level Movies,
Weapons, map) with its open, close and page transitions, the vendor
(monitors, item model, prices), a prerendered cinematic (4:3, bars), an
in-level movie with subtitles, the O2 gauge underwater. The setting
switches live from the Camera page; 4:3 is unchanged with it off.

**Not seen yet.** The Suck Cannon meter, the ship HUD, boss health bars
(they use the same slots: right-anchored slots go to the edge, slot 12 is
centred), the Visibomb's camera view, the hoverboard races' HUD.

### q4, owner's first round (2026-10-19, commit cce4e1a)

- **Pop-in at the sides.** The first build put the field of view back after
  UpdateViewContext ran. But TfragProc, TieProc, ShrubProc and MobyProc load
  the view record's +0xA0..+0xBF themselves every frame for their side
  planes, so they culled at the 4:3 edges. The widened value now stays in
  the record. On the next call the hook recognises its own value by its
  bits (it keeps the bits it wrote and the game's value they stand for), so
  the widening never compounds. A view built in 4:3 (setting off, a render
  to a texture, the vendor's monitors) gets the game's value back.
- **The HUD's anchored elements move after they draw.** HudDraw calls
  each slot's draw callback (+0x18) through a wrapper that notes the
  stretch of the chain the slot wrote. The squeeze then adds the edge
  offset to those vertices. Moving the slot's x before the draw (the first
  build) broke the ammo display: its draw (`func_L00_0023B140`) passes
  x + width as its backing's width, a slip in the original that is
  harmless at x = 20. The edge offset is 64 + 2 pixels after the squeeze.
  The parked meters (the Suck Cannon, O2 and Morph-o-Ray gauges) sat with
  their left column on the screen's last pixel and showed for a few
  frames. The quick-select ring (the edition's own draw) still moves by
  its slot's x, half the way out, and its L1 glyph's clamp moves with it
  (`ee_ws_ring_shift`).
- **Toggling the setting in the menu.** The pause menu does not rebuild
  the view while it is open. The view is now rebuilt (UpdateViewContext,
  then the frame transform) when the setting differs from the one the
  full-screen view was built with.
- **The fighter jet's HUD** (Pokitaru `func_L11_00313218`, Gemlik
  `func_L13_002BAA68`, Drek's fleet `func_L17_002ED498`). It is a draw
  callback the ship registers every frame, not a HUD slot. Its
  registration's address is pointed at a bracket stub, and each of its
  draws is moved by where it sits (left third out left, right third out
  right, the middle squeezed in place). A packet touching or overlapping the one
  before it moves with it (2026-12-22): the chain's paging can cut a line
  of text anywhere, and the jet's "Mission Completed" cut before its "d"
  left that letter, centred just past two thirds, out at the right edge.
- **Paging pairs.** SetupGifPaging leaves a hole that DoGifPaging fills
  with a NEXT out to the texture uploads, which NEXT back. The chain
  walker stopped at the first NEXT, so a draw with its own paging pair
  (the jet's "Quit?" prompt, `func_001FBE80`, called from game mode 4's
  frame at `func_L00_001F9248` + 0x60) stayed stretched. The packets are
  laid out in order in the buffer, so the walk now goes on.
- **The credits** (game mode 7, `func_L00_001F92E8`). The frame copies a
  full-screen picture straight into the draw buffer with an IMAGE transfer
  (`func_001F7680`, + 0x24). A copy cannot be narrowed, so in 16:9 the
  picture is copied into the Z buffer's memory instead (byte 0x1E0000;
  nothing in this mode draws in 3D). It is drawn from there as a texture
  into the middle 3/4 of the frame, with Z writes masked, the Z test set
  to always and black bars at the sides. The Z memory is then zeroed with
  an IMAGE transfer that REFs a 16 KB block of zeros 56 times. The name
  tags (`func_L00_001FCC50`, + 0xC8) are squeezed. The vertical stripes
  between slides are the credits' own transition.

**Verified in PCSX2 (owner and session):** the cull field stays at 0.84
(Orxon pan), the ammo backing, quick select's L1, toggling in the Camera
page both ways, the Pokitaru jet's HUD against 4:3 and its "Quit?" prompt
(owner), the credits, the Suck Cannon meter's slide-out (owner). **Not
watched yet:** boss health bars, the Visibomb's view, the hoverboard
races.

**Ship landings and take-offs stay widescreen (2026-10-19, owner's request).** A level's arrival and departure flights (game mode 6) are no longer
pillarboxed: they get the Hor+ view like play. Cinematics (game mode 2) and
letterboxed scenes keep the original framing with pillars.

### q4, owner's second round (2026-10-19, commit db4a9ac)

- **Hoverboard races** (Rilgar, Kalebo III). The bottom bar's slot
  (`func_L05_00266D10`, slot 5: the bar, Lap, Place) draws at fixed places
  across the whole screen, so moving it whole put Place on top of the
  time. It is stretched instead (`HUD_STRETCH`): a draw narrower than half
  the screen goes to its half's edge; the bar's wide pairs of vertices
  (more than 64 pixels apart) move each end by its own half, so the bar
  reaches both edges. The time (`func_L05_002670A0`, slot 7, anchored
  right) is squeezed in place: moved whole, its minutes and seconds were
  pieces in different halves and parted.
- **The flight to a planet.** The transition (`func_002305A0`, space.c in
  the decomp) runs from the leaving level's program; its planet and stars
  get the 16:9 view like any frame. The planet's name is a 256 x 32
  picture 32 pixels from the left (`func_0022FD20`), bracketed at + 0x140
  and squeezed out to the left edge like the HUD's left elements (walker
  mode `CHAIN_LEFT`).
- **The pause menu's item previews** (Weapons, Gadgets, Quick Select) were
  three quarters as wide as in 4:3. Each panel draws into a render target
  (`func_001F7A50` at `func_L00_002781D8` + 0x458, which builds a view of
  the target's size with a field of 1.0; the panel at + 0x49C), drawn back
  as a quad that the edition squeezes. Mobys are projected through the
  frame's camera block (`func_001F2608`: the camera times the view's
  projection, `D_00187040` and its copy at view + 0x280), which the frame
  built from the widened main view: narrowed by the view and again by the
  squeeze. Before the target is set up the block is now built from the
  main view as 4:3 (the view record up to + 0x280 and the screen record
  are put back as they were), and after the panel has drawn it is built
  from the widened view again. A first attempt rebuilt the view inside the
  target and changed nothing: the target's own view was already the same
  in 4:3 and 16:9 (both records captured mid-pass).

**Verified in PCSX2:** the race HUD (owner); the previews (the bomb-glove
ammo model 130 px wide on a 16:9 output, against 135 expected from 4:3 and
105 before; owner); the planet name (owner); boss health bars and the
Visibomb's view (owner). Every item of the original request has now been
seen in game.

### q4: the Trespasser puzzle (2026-10-20, owner's report)

**Owner's report.** The Trespasser's screen was not adjusted for 16:9.

**Cause.** The puzzle (TrespasserPuzzleUpdate, `func_L02_002D9F08`; in
levels 2, 4, 6, 8, 11, 13 and 18) draws its three rings, the beams and the
markers as 2D quads about the screen's centre (DrawEllipticalArc,
DrawRadarArrow, RingMarker_DrawScroll, through AppendDisplayListEntry into
the VIF chain at the cursor). It does this from a draw callback
(RingMarkersDraw, `func_L02_002DA820`) that it registers each frame of the
puzzle view (+ 0x3B0, AddDrawCallback), the way the ship HUD does. That is
not HudDraw, so nothing squeezed it, and in 16:9 the circles were a third
wider than tall.

**Fix.** The registration's `lui`/`addiu $a0` (+ 0x3A8, a `bc1f`'s delay
slot, and + 0x3B4, the `jal`'s) point at `ee_ws_br_tres_NN`
(`src/ws_hooks.s`, site 64 + level), which brackets the callback. Its
drawing is squeezed about the centre (`CHAIN_PLAIN`). The puzzle's camera
view of the lock gets Hor+ like any frame. The levels' addresses come from
OpenRAC's catalogue (`trespasser_draw` in `src/widescreen.c`,
`trespasser_patches` in `tools/overlay_patch.py`).

**Verified.** The Trespasser's screen in 16:9 (owner, 2026-10-20).

### q4: the flight after a title-screen load, and the countdowns (2026-10-20, owner's report)

**Owner's report.** Loading a 16:9 save from the title screen, the ship
flight was not widescreen; loading in game it was. The Nebula G34 warship's
self-destruct timer did not adjust its size for 16:9.

**Cause: the flight.** The flight to the planet (DoSpaceTransition, game
mode 6, drawn by DrawSpaceFlightFrame `func_002305A0`) runs from whichever
program is running. In game that is the level's, which the edition patches.
From the title it is the frontend's, which nothing patched. There are two:
after power-on the title runs the boot executable's own code (every
function at its own address), and quitting a level to the title loads
`frontbin` (table of contents + 0x4F8). frontbin is not compressed: it is
chunks {destination, size, pad, entry} that the core's ParseBin
(`func_0012DA38`) copies into place, the same functions linked at other
addresses (UpdateViewContext 0x1F2E58, DrawSpaceFlightFrame 0x22FD48, the
planet name 0x22F4C8). Its data is at the executable's addresses (view
0x18CE00, chain cursor 0x161000, game mode 0x15F6E8).

**Fix.** `tools/gen_frontend.py` finds those functions in frontbin by their
instructions (the executable's, with jump targets and %hi/%lo halves
masked; one match each) and the data from their lui/addiu pairs. It writes
`build/modseg/gen_frontend.c` (`ee_fe_*`, boot then frontbin) and patches
both frontends as a level is patched: UpdateViewContext's entry goes to
`ee_view_hook` with id 19 (boot) or 20 (frontbin), its +0x68 read reads
+0xBC, and the planet name call goes to `ee_ws_br_planet_name`. The boot
executable is patched after OpenRAC's `boot_elf.py` (`release.py`, `patch-elf`),
frontbin's sectors by `overlay_patch.py` (feature widescreen). In the
frontends `ee_view_pre_c` widens the view only in game mode 6, which only
DoSpaceTransition sets (both frontends start with 0), so the title and its
menus stay 4:3 as the owner chose. The frontend's view does not change
`view_applied` (the levels' toggle check).

**Cause and fix: the countdowns.** Blarg Station's self-destruct
(TimerMobyL06_Draw `func_L06_00303630`) and the timer moby of Quartu and
Drek's Fleet (TimerMoby_Draw `func_L15_002D8BB0`) draw a UI frame and large
centred digits from a draw callback registered every frame
(AddDrawCallback with a lui/addiu of `$a0`: `func_L06_00302FE8` + 0x534 /
+ 0x540, `func_L15_002D7C00` + 0xCA8 / + 0xCB0), like the Trespasser's
rings. The pair points at `ee_ws_br_timer_NN` (site 96 + level) and the
drawing is squeezed in place (`CHAIN_PLAIN`), so frame and digits stay
together wherever the timer sits.

**Verified.** Built (`pack.sh --quick`); the image's boot executable,
its frontbin and levels 6 and 15 hold the new words. In game (owner,
2026-10-20): a 16:9 save loaded from the title screen flies in 16:9, and
the self-destruct countdown has the right proportions. The owner's report
does not say whether the title-screen load was from a fresh boot (the boot
executable's copy) or after quitting a level (frontbin's); the other one
was not reported separately.

**Quartu and Drek's Fleet (2026-10-21).** The timer keeps its shape in
16:9. Its digits turn faint and see-through with Ratchet swimming on the
water's surface, and its black backing vanishes at some camera angles. That
is retail: the timer is a draw callback (TimerMoby_Draw, run from the
world's draw-callback pass among the 3D effects), so it draws with whatever
blending and depth test the 3D drawn before it left on the GS. With the
timer's registration put back to retail's words (func_L15_002D7C00 + 0xCA8
and + 0xCB0, the lui/addiu of func_L15_002D8BB0), the backing is missing on
the platform and the digits are see-through in the water just the same.

**The countdowns drawn after the HUD (2026-10-22), working.** A
deliberate improvement on retail. The timer's
registration names `ee_ws_timer_NN` (Blarg Station, Quartu, Drek's Fleet),
which only notes the moby; DrawWorld's DoGifPaging hook (`ee_ws_pillars_c`,
after the HUD block, every frame) draws the countdown there, in the HUD's
2D state, squeezed in place in 16:9. In 4:3 too. The old bracket path for
the timers (`WS_SITE_TIMER`, `ee_ws_br_timer_NN`) is gone. Tested on
Quartu, over water and turning the camera.

### q4: the 16:9 row on the title screen's Video page (2026-10-21, owner's request) — working

**The page.** The title screen's Options are Language, Video and Sound;
Video is a toggle-list page (ToggleList_PadInput and DrawCheatsMenu, the
Subtitles and Controls pages' kind) with one entry {label, flag, on, off,
special}: "Video mode (50Hz or 60Hz)", flag `0x16044C`, 50Hz/60Hz, special 1
(its confirmation popup). `tools/gen_frontend.py` finds the list in both
title-screen programs (the boot executable and frontbin; the widget at
`0x1D4F40`, executable data, in both) from the Options rows' labels, and
points the widget's entries (+0x34) at `ee_fe_video_entries`: the Video mode
entry, then {"16:9 (widescreen)" (0x540D), `0x15EEBA` (gCheats[10], the
Camera page's flag), On, Off, 0}. The title screen itself stays 4:3, as the
owner chose (q4 above): the setting is for the game.

**Its label.** The title screen's msg_string was not hooked, so it could not
answer the edition's ids; both programs' copies now jump to
`ee_msg_string_hook` like every level's, with ids 19 and 20
(`src/text_hook.s` reads their msg_string from `ee_fe_msg_string`).

**New game.** A save's own setting applies when it loads (the flag is in its
cheat block). Starting a new game resets the game state from the disc's
initial state (`func_00209DC0`), which zeroed the flag; retail keeps the
volumes and stereo setting across that reset, so the title screen's programs
keep 16:9 across it too: their seven calls of the reset (in each program)
go to `ee_fe_reset_19`/`_20` (`src/ws_hooks.s`), which run the program's
reset with the byte kept (`src/widescreen.c`, `ee_fe_reset_c`).

**Words.** Boot executable: 2 (msg_string) + 1 (entries) + 7 (reset calls),
with the widescreen and movie volume words, 26 in all; frontbin: the same
10.

**Verified in PCSX2** (a copy of the owner's Mcd003, PCSX2.ini pointed at it
and restored, the copy deleted after): the Video page lists both rows, the
new label in English; Cross on the new row turns it on (`0x15EEBA` = 1), the
title screen staying 4:3; New Game into an empty slot of the copy: the flag
stayed 1 through the reset and Veldin's opening cutscene showed the 16:9
side pillars. Not run: "Continue without saving" (the same reset calls),
and the 60Hz row (unchanged). The page's panel was sized for one row; two
fit inside it with small margins.

### q4: the title screen in 16:9, the intro after New Game, the story's title cards (2026-10-21, owner's report) — cards, logo and PRESS START were still stretched (owner's screenshots); fixed in the next entry

The owner's report on the title screen's 16:9 row: (1) the title screen
should itself turn 16:9 when the setting is on, as the game does (this
reverses the 2026-10-20 choice to keep it 4:3); (2) after New Game the
prerendered intro movies played stretched; (3) the title cards before the
story's cutscenes ("Kyzil Plateau, Planet Veldin / (11:13am local time)",
"Chairman Drek's flagship / Veldin Orbit", "Approaching Planet Veldin...")
were stretched, in the intro and between planets.

**One table per function, 21 programs.** The title screen's two programs now
get the same 16:9 hooks as a level, so the hooks' code had to find its
functions and data there too. `tools/modseg.py`'s per-program tables
(`LVL`, `LVL_DATA`) grew from 19 entries to 21: the 19 levels, then the boot
executable (its own addresses) and frontbin (`tools/gen_frontend.py`
`places`/`data_place`: each executable function found in frontbin by its
masked code; the five short ones that match in several places take the
match at their nearest uniquely found neighbour's distance, frontbin being
the executable's functions in order with some left out; a function frontbin
lacks, like the credits' picture copy, gets 0). Data stays at the
executable's addresses in both, read from the same lui/addiu pairs; data
read from a level's own function takes the executable function given in
`LEVEL_DATA_FRONTEND` (the menu state, from the Sound page's input), else 0.
A function only the executable has (the title's menu renderer) gets 0 for
the levels. `ee_level_of_call` matches all 21 (skipping zeros);
`ee_program_of_call` gives -1 instead of the fallback. The ad hoc
`ee_fe_*` tables of q4's flight, the Movie volume and the HUD icons are
gone: they read the same tables now, and msg_string's hook indexes its
table with ids 19 and 20.

**The title screen in 16:9.** The view hook widens the view in every game
mode on the title screen (it was only mode 6, the flight). The title's
programs get DrawWorld's five 2D calls (`EE_SITE_WS_*`, the same offsets as
a level's) and their menu renderer's eight panel hooks: the title's
renderer is `func_0021A610`, a sibling of the levels'
`func_L00_002781D8` with the same calls at other offsets (`+ 0xBC` the
panel's DrawMobyList; `+ 0x1A4` projection, `+ 0x250` fill, `+ 0x358`
direct draw, `+ 0x430` render target, `+ 0x474` texture, `+ 0x5E0` quad,
`+ 0x670` last pass; `+ 0x70` is a list of four background objects, not
hooked); `renderer_of_call` names the program from either renderer.

**The intro movies.** They play from the title screen's program, whose
movie decoder now has the same setImageTag hook as a level's
(`func_0023E298 + 0xF8`), so they are pillarboxed.

**The title cards.** The transition (`func_00233308`) calls
PlayStoryTransition (`func_00232EF0`) before the story's movies: a frame
loop of its own drawing each line as two 512-wide strips straight into the
chain, a scrolling backdrop (`func_00232A00`) and the line's picture
(`func_001F5800`), up to two lines. They are pictures, not text: msg_string
never sees them (checked with a new debug watch, docs/DEBUGGING.md). The six
draws (`+ 0x1E0, 0x228, 0x280, 0x2C0, 0x30C, 0x33C`) are bracketed
(`WS_SITE_STORY_CARD`, `ee_ws_br_story_card`) and squeezed about the
centre, in every level and in both title-screen programs; the card's frames
are always full screen, so the setting alone decides.

**Words.** Each level 6 more (the cards); the boot executable 46 in all;
frontbin the same.

**Verified in PCSX2** (a copy of the owner's Mcd003, PCSX2.ini pointed at it
and restored, the copy deleted after): with the title screen's 16:9 row on,
the title's scene widened at once and its panels and text kept their
shapes (Video page, main menu, New Game slots, the logo screen); New Game
into an empty slot: the first card ("Kyzil Plateau, Planet Veldin") drew in
the middle of the frame, the intro movie came pillarboxed (the picture in
the middle 3/4), and the next card, "Approaching Planet Veldin...", was
centred and 460 pixels wide in the 960-pixel frame where unsqueezed it
would be 613. Not run: the cards between planets (the same function and
hooks in the levels), and a 4:3 comparison of the title logo's place.

### q4: the title cards, the title logo and PRESS START, measured (2026-10-21, owner's second report) — confirmed fixed by the owner

**The owner's report.** Screenshots of retail at 4:3 next to the edition at
16:9: the title cards were still stretched, and the title screen's logo and
PRESS START were stretched. Measured on them: the card's first line 684 px
(retail) against 910 (edition), the logo 700 against 935, PRESS START 390
against 515, all a third too wide. The previous entry's verification was
wrong: it measured the card in 16:9 alone, with no 4:3 reference, and never
looked at the logo.

**Why the cards stayed stretched.** The squeeze leaves alone any primitive
whose vertices span the whole screen (fades, tints, bars: `full_width`), and
the cards' strips are exactly that: 512 wide. The bracket ran and changed
nothing. The story card bracket now sets `ws_force_full`, which makes the
squeeze take full-width primitives too, for that bracket only.

**The logo and PRESS START.** The title screen's frame is
Transition_DefaultDraw (`func_001EB7C0`, only in the title screen's
programs; frontbin's copy at `0x1EB518`), not DrawWorld, so none of the
DrawWorld hooks reach it. It draws the logo (DrawTexturedQuad at + 0x19C:
256 x 128 at x 236, while `D_0015F050` fades it) and PRESS START (+ 0x210:
the language's picture, effect texture 4 + language) itself. Both are
pictures, not text: a msg_string watch on "Press Start" (0x5227) never
fired. Both calls are bracketed (`WS_SITE_TITLE`, `ee_ws_br_title`) and
squeezed about the centre, which keeps their retail size and place on a
16:9 screen. The menus on the title screen go through its menu renderer,
hooked in the previous entry.

**How it was verified this time.** Every element captured with the setting
off and on (the byte written over PINE, nothing saved), its width measured
in the capture: a 2D element drawn right for 16:9 must come out at exactly
0.75 of its 4:3 width, which a 16:9 screen stretches back to retail's size.
PCSX2 at 16:9, window 2560 x 1440:

| Element | 16:9 off | 16:9 on | Ratio |
|---|---|---|---|
| Logo (the copper RATCHET word) | 1140 px, centre +531 | 855 px, centre +400 | 0.750 (centre 0.752) |
| PRESS START | 811 px | 609 px | 0.751, centred |
| Card 1, "Kyzil Plateau, Planet Veldin" | 1206 px | 904 px | 0.750, centred |
| Card 2 (57 s into the intro) | 1231 px | 923 px | 0.750 |
| Main menu, New Game button | 261 px (640 wide capture) | 196 px | 0.751, centred |

Against the owner's retail screenshot: the card's first line is 684 / 1080 =
0.633 of the screen's height there and 904 / 1440 = 0.628 in the edition.
New Game ran on a copy of the owner's card (PCSX2.ini pointed at it and
restored, the copy deleted). A card between planets is right too
(entering Novalis).

## x2: the hoverboard races' Devastator is item record 36 (2026-10-19) — fixed, verified by the owner

**Owner's report.** In the Kalebo III hoverboard race the game froze at the
first Devastator ammo pickup, in 4:3 and 16:9 alike.

**Cause.** Record 36 is not unused. The races' ammo pickup (class 0x1D6;
NTSC decomp `ui/help/00237488.c`) puts item 36 in Ratchet's hand
(hero + 0x20B8) and adds to its ammo (`weapon_ammo_counts[36]`); the hero
then loads the record's class as the gun (`func_00205270`, the hand
gadget loader: hero code at `func_L00_0020F118` + 0xB0 even tests for 0x24).
With the Charge Boots' class (2000) in the record, the loader found no such
gun among the level's 21 (`0x1B0340`, count at `0x1600C8`), unpacked from
`D_001CBEA0[21]` = 0 and the game ran into the retail halt routine
`func_L00_0024EC20` (two `teq $zero, $zero`). Read from a PCSX2 state of
the frozen game: Cause 0x34 (trap), EPC `0x24A260`, the thread's ra
(kernel save area) in `func_00205270`, $s2 = 0x7D0. Retail also clears a
hand item 0x24 at the pause entry (`func_00219C70`), and the item switch
treats 0x24 as its temporary item.

**No free record.** Record 0 is "nothing" and record 1 is Clank on the back
(the back slot's "no pack": no name, no icon); a test build that moved the
boots to 1 turned Clank into a boot. Relocating the 37-record table would
mean about 47 code sites per level.

**The swap** (`ee_race_item_frame`, at the start of every gameplay frame,
before the hero update; `tools/gen_items.py` writes record 36's address and
both versions per level). Record 36 holds retail's words while Ratchet is
on the hoverboard (control mode 0x16) or item 36 is in his hand, and the
Charge Boots' otherwise.

- **Worn boots read the same record.** With retail's words in it they were
  attached as the Devastator is, near Ratchet's hand (owner). On the board
  the boots are taken off (pending "no item", 0x26), and the record
  switches only once they are off, unless a pickup has put item 36 in the
  hand. They go back on once Ratchet is in normal control, item 36 is out
  of his hand and the record holds the boots' words again. Putting them
  back the frame he left the board (the race's Devastator still in his
  hand, the record still retail's) loaded a second Devastator into the
  hand gadget's buffer: a second Ratchet appeared and threw the real one
  across the level (owner). A one-second idle wait fixed that but felt
  clumsy (owner); the record test is what makes it safe.
- **The pause menu.** Quitting a race can open the pause menu before any
  gameplay frame has run off the board, and the Gadgets page showed the
  Devastator as the Charge Boots (owner). The mode-0 frame's two calls of
  the pause entry (`func_L00_00299250` + 0x36C, + 0x434) go to
  `ee_pause_entry_c`, which puts the boots' words back first, unless item
  36 is in the hand.
- A boots slot holding 1 (a save from the Clank build) is turned back into
  the boots.

**Verified in PCSX2 (owner, Kalebo III):** races with and without the boots
worn, finishing and quitting, the Devastator pickup, the Gadgets page right
after quitting, the boots back on after a race. Session: records 1 and 36
read back as Clank's and the boots' off the board; the pause hook patched
at both sites.

## Controls page: the Strafing toggle, and "Quick Select pause" (2026-10-19), page and box confirmed by the owner

**What changed.** The Controls page (Options → Controls) has two toggle rows
now: **Strafing** (new, id 0x540E) above **Quick Select pause** (0x5403,
relabelled from "Quick Select Pause" at the owner's request). Movement
comes before items, so Strafing goes first. Strafing is **off by default**
(owner's request): until a player turns it on, L2 and R2 work as in retail
(they mirror L1 look and R1 crouch).

**Setting.** `EE_SETTING_STRAFE` in src/modseg.h = `0x15EEB9`, `gCheats[9]`:
the last free one of the cheat bytes retail never touches (8 Charge Boots,
10 16:9, 11 quick select pause). It is saved with the file, 0 in every
retail save and new game, and no earlier edition build wrote it, so
existing saves come up with Strafing off.

**Menu.** `tools/gen_menu.py` writes the page's toggle entries as two rows,
`{label, &flag, on, off, 0}` each, plus a zero row. The toggle list widget
(update `func_L00_0027FA68` in level 0) walks entries until the zero label;
retail's Help page (kind 0x13, entries 0x4F9F/0x4FA0 on 0x15EF1C/D) is a
two-row page on the same widget, with the same panel sequences as
Subtitles' one-row page, so the panel does not size itself by row count.
Our page keeps the vibration template's wider panels (sequences 118-123),
but its list panel (123) ends one row high, half-height 971 against
Subtitles' 1441, and the owner's first test showed the two rows filling it
to the edges. Retail uses 123 for the cut vibration page only, so
`ee_controls_panel` (src/quick_select_pause.c) raises the last key frame's
corners (joints 1-4, z) to 1441 in the level's class data the first time
a pause panel draws (called from the panel draw hook in src/widescreen.c,
in 4:3 too). The opening frames before it already reach 1440-1518, so
the box now settles the way Subtitles' does.

**Gate.** `ee_pad_parse_c` (src/strafe.c) returns straight after the game's
parse (and the q2 ring's L1/R1 masking) while the setting is off: L2 and R2
stay in the pad, and `ee_strafe_held`, `strafe_grace` and `strafe_flip`
are zeroed. Every strafe hook keys on `ee_strafe_held` or `strafe_grace`,
the camera patch (`strafe_camera`) included, so they all fall back to the
game's own code.

**Verification.** `bash tools/pack.sh --quick` built; the generated entries
are right in all 19 levels. Not run in PCSX2 (owner's machine had been in
use); owner test: the Controls page shows both rows without clipping, each
toggles on its own, strafing works only with its row on, L2/R2 crouch and
look with it off, and the setting survives a save and load.

## Controls page: the Control layout row (2026-10-23), confirmed by the owner

**What changed.** The Controls page has a third toggle row, **Control layout**
(id 0x5413) with the choices **Classic** (0x5414) and **Future** (0x5415), above
Strafing. It defaults to Classic. `GetControlLayout()` (src/control_layout.c)
returns `EE_LAYOUT_CLASSIC` (0) or `EE_LAYOUT_FUTURE` (1); no button binding or
prompt reads it yet.

**Setting.** `EE_SETTING_CONTROL_LAYOUT` in src/modseg.h = `0x141A64`. All four
never-read cheat bytes (`gCheats[8-11]`) are in use, so the byte lives in the
saved statistics block's spare bytes after the Movie volume (q2; save block
0x11), which retail keeps and re-saves without reading. The save format and its
size do not change. 0 is Classic and 1 is Future; a retail save, a wiped block,
the new-game reset and any other value all read as Classic. The challenge-mode
carry-over keeps it with the quick-select pages (`ee_qs_carry` copies 24 bytes
from `EE_QS_PAGE_NEXT`, which reach this byte).

**Menu.** `tools/gen_menu.py` writes the row as `{label, &byte, Future, Classic,
0}`: the toggle widget shows the first name for a nonzero byte, as the other rows
show "On" first.

**Panel.** The list panel was sized for two rows (`ee_controls_panel`): its
half-height goes from 1441 to 1600 (`PANEL_HALF_NEW`, src/quick_select_pause.c),
which fits three rows. A row is about 970 high; the old panel's 2882 fell just
short of the three rows' 2910.

**Verification.** Tested in PCSX2 on a full build: the page shows the three rows
without clipping, the row flips between Classic and Future, and the choice
survives a save and load.

## x5: L2 and R2 reach the game outside play (2026-10-23) — fixed; checked in PCSX2

**What was wrong.** With Strafing on, `ee_pad_parse_c` (src/strafe.c) took L2
and R2 out of every pad word in every game mode, so everything else that
reads them stopped working: the cutscene skip (CutsceneModeUpdate,
func_L00_0029A300, game mode 2: all four shoulder buttons held with Start,
`(held & 0xF) == 0xF`), the credits' fast-forward (mode 7, the same four),
the pause menu's item-code entry (PauseCheatEntry, func_L00_00284410: L1
and R2 held, `(held_unmasked & 0xF) == 6`), the fast scroll of its text
pages (L2, func_0021B298), and the hoverboard's L2 and R2 tricks (control
mode 0x16; func_L05_00254030 picks a trick per shoulder button, `held &
0xF`).

**Fix.** The strafe takes the triggers only in play: `ee_in_play()`
(src/control_layout.c) is game mode 0 (the level's D_0015F6A8, LEVEL_DATA
`game_mode`) and not the hoverboard (hero + 0x208C != 0x16). Elsewhere
`ee_strafe_held`, the grace and the flip are cleared and the pad is left as
the parse made it. In both layouts; Classic's Clank and Giant Clank rule
(the triggers cleared and doing nothing) is unchanged.

**Verification.** PCSX2, Challenge Mode save on Veldin 2, Strafing on,
Classic (debug pad over PINE): paused, L1+R2 reads 0x6 and the four
shoulder buttons 0xF in held, unmasked and raw (before: 0x4 and 0xC); in
play R2 still strafes (`ee_strafe_held` 2) and is hidden from the game.
Not run: a cutscene skip, the credits, an item code, a hoverboard race.

## The Future control layout (2026-10-23)

**What it does.** With Control layout set to Future, Ratchet's buttons move
toward the later games': crouch and everything built on it (the crouch
jumps, Comet-Strike, Power Slam, the ledge drop, the Hydro-Pack's jets, the
Thruster-Pack's double tap to hover and the Charge Boots' double tap to
dash) are on R2; R1 does exactly what Circle does (fire the weapon, use the
gadget in hand), with both together counting as one press; and strafing
(when Strafing is on) is L2 alone, which also steers the Thruster-Pack's
hover. L1 still looks, and with the quick-select ring open L1 and R1 still
turn its pages. The prompts follow: weapon prompts show R1, crouch and jets
prompts R2 (also the German prompts that write "R1-Taste" in words), the
three prompts that name two buttons for one action name the one Future
uses, and the Charge Boots' description says R2. Gadget prompts keep
Circle. Classic is retail's buttons and text.

**The buttons (src/control_layout.c).** Every button test of Ratchet's reads
pad 0 (D_0013CA40) after the game's pad parse (func_002181F0): held, pressed,
released and the 30-entry ring of pressed words that PadPressedWithin
(func_L00_00267BA8) searches. Crouch and its moves and the Hydro-Pack's jets
test R1 or R2 (0xA), so retail already crouches on R2; the Thruster-Pack's
hover (its entry at the end of Hero_TryLaunchGadget, func_L00_00228770, and
its exit in the hero update) and the edition's Charge Boots dash test R1
(0x8) alone; every weapon and gadget tests the hero's item button mask (hero
+ 0x10A0, 0x20 from func_L00_0020F118) or Circle directly. So Future gives
the game Circle for physical Circle or R1 and the game's R1 bit for physical
R2, and no game code changes. The remap runs in the pad hook
(`ee_pad_parse_c`, src/strafe.c) right after the parse, and works the edges
out again from the merged buttons the way the parse does (pressed = held &
~prev_held, released the reverse, none while + 0x18C counts down), using the
previous frame's physical buttons (+ 0x1AC) merged the same way: pressing R1
while Circle is held, or letting go of one of the two, makes no edge, so a
single-shot weapon never fires twice and the Tesla Claw never sees a false
release. The raw (+ 0x1B0..) and unmasked (+ 0x1C0..) words and + 0x348 stay
physical: menus and the quick-select ring read the unmasked ones, and the
ship flights read the raw ones (their missiles fire on R1 or Circle in
retail already).

**Where it applies.** Gameplay (game mode 0) as Ratchet or Clank. Giant
Clank keeps retail's buttons, as does the hoverboard (control mode 0x16:
its four tricks are L1, L2, R1 and R2, `held & 0xF` in func_L05_00254030), and
so do the pause menu, cutscenes, vendors and every other game mode: the
pause menu's Circle confirms, the item-code entry (L1 and R2 held) and the
cutscene skip (all four shoulder buttons with Start) work as in retail. The
remap also waits while the quick-select ring is open and on frames the game
has locked the pad (+ 0x1CC, read before the parse, which resets it). Turret
cannons, the Visibomb's detonation and the Hologuise fire on R1 too, being
Circle to the game. The strafe likewise takes its trigger from the game only
in play (both layouts; see "x5: L2 and R2 reach the game outside play"), and
in Future not as Giant Clank, who looks with L2 as in retail.

**The prompts (src/control_prompts.c).** The game keeps no record of whether
a prompt is about a weapon or a gadget: a help request (help_request) carries
only the string id, and the item table puts weapons and gadgets in the same
(hand) slot. So the prompts are listed by string id: 7 weapon prompts
(Circle -> R1), 19 crouch and 1 jets prompt (R1 -> R2), and the three that
name two buttons (0x2EE3 and 0x2EE4, the Thruster-Pack's hover and strafe,
and 0x4F15, the ledge drop). The 13 gadget prompts, the menus, the ship's,
Giant Clank's and the hoverboard's prompts are not listed. Prompts live in
the loaded text table (D_0015F780: entries {text, id, voice, 0}; count at
D_001997D0 + 0x2C): the level's, and while the pause menu is open the global
one, which MenuTextBank_Load loads into its own buffer and MenuTextBank_Restore
swaps back. The help popups read it directly (Help_Open, Help_Update,
Help_Draw), not through msg_string, so the text is changed in the table.
The font draws bytes below 0x20 as button glyphs (FontPrint, func_001F6668:
0x11 Circle, 0x15 R1, 0x16 L2, 0x17 R2) and no code takes an argument, so
each change is one byte for one byte, and none needs a record to undo: no
weapon prompt shows R1 and no crouch prompt R2 in any of the five languages.
The two-button prompts are copied with their glyphs mapped and a glyph that
repeats across the short joining word merged ("L2 or L2" -> "L2"; or, ou,
oder, o, y, et, e, und), which keeps retail's translation, and their entries
point at the copy while Future is on. Each frame the pad hook brings the
table in force to the layout; the prompts' entries are found again when the
table, its size or an entry changes, and the text set again when the layout
changes or a byte the last pass set no longer holds (a table loaded again).
The title screen shows only menu prompts and is unchanged.

**Not changed.** The HelpDesk's voiced lines still say retail's buttons, and
the Help Desk's controller diagrams (help_controls images) have retail's
labels drawn in.

**Verification.** `control_layout.c` and `control_prompts.c` were also run
on a PC against all five languages' global text: Classic leaves every string
as retail; Future changes exactly the listed prompts; Classic again gives
retail back byte for byte, also after a pause-menu table swap, a table
loaded again and a setting change made in the pause menu; the pad tests
cover the merged edges, the R2 mapping, the lock frames, Clank, Giant Clank,
the hoverboard, the pause and the ring. In PCSX2 on a real save (Veldin 2,
Thruster-Pack worn, Strafing on; the setting byte written over PINE, debug
pad input): Classic as before (R1 crouches, double-tapped hovers, R2 and L2
strafe, Circle fires, retail glyphs); Future: R2 crouches and its double tap
hovers, R1 fires the Blaster and does not crouch, L2 strafes and R2 does
not, Circle and R1 together or overlapping leave one Circle press in the
game's press history; the level's table and the pause menu's global one
(loaded by the Help Log) show the Future glyphs, the Moves page draws
"Crouch with R2" and "To drop down hit R2", and choosing Classic in the
pause menu gives retail back in both tables. Not run in game: the
Hydro-Pack, the Charge Boots, Clank, Giant Clank, the hoverboard, the
setting changed through the menu row.

## Kalebo III's sign reads GADGETRON (owner's extra item, 2026-10-19) — confirmed by the owner, near and far

**What the discs have.** The rotating ring on Kalebo III's main building is
moby class 1891, which only that level holds: a half ring of nine 3D letters,
placed twice back to back. The NTSC disc spells GADGETRON; the PAL disc
spells GALACTRON and carries no other copy of the ring (its two gameplay
files, NTSC and PAL, place the same class; the flat GADGETRON card, class
1871, is a different shared class). So nothing can be switched back on, as
the Commercials were: the class has to be rebuilt.

**How it is rebuilt, from the PAL disc only** (`tools/gen_sign.py`, input
wrench's unpack of the owner's PAL disc). Each letter is a flat plate,
extruded radially: a front face (texture 1), back and walls (texture 0),
flat-shaded. GALACTRON and GADGETRON share G A _ _ _ T R O N:
- the six shared letters are the PAL letters turned about the ring's axis to
  where the NTSC letters stand (T R O N by -1.3623 degrees, G A by +0.7377;
  measured on the NTSC sign, where they match to 0.0003 units), and the
  second G is the first one turned by -51.5149 degrees;
- the D and the E are built from the L: its stem, its foot's height (0.184
  of the letter), the T's top bar height (0.831), and the L's front and back
  planes, cut where the strokes meet as the NTSC letters are. The E is the
  stem with three bars, the D the stem with two bars and a bowl of ten
  18-degree segments between two half ellipses. The few shapes the PAL disc
  lacks (the E's bar lengths and middle bar, the D's curve) are measurements
  of the NTSC letters, kept as numbers in the tool.

Read back with OpenRAC's moby reader: 968 triangles (as the NTSC class),
every vertex within 0.012 units of an NTSC vertex (the E's plate is tilted
0.005 differently), 954 of 968 normals within 1 degree.

**Packing.** The edition's wrench fork, `mobyconvert --mesh`, packs the mesh
into both LODs with wrench's own builder and keeps the rest of the class,
giving the packets the conventions every retail R&C1 moby has (one matrix
transfer, vertex IDs 0xff, the class's texture registers, index streams
padded to whole quadwords). The class's bounding spheres (header +0x30 and
its sequence's) are recomputed as the smallest sphere around the vertices.
`gen_sign.py` refuses a class with more than two texture blocks in a packet
or with colour multipliers not padded with zeros.

**In the image.** Quick route: `tools/splice_sign.py` replaces the class's
blob in Kalebo III's core data in place (its space grows by whole 0x100
steps, +0x3300; every core offset past it moves), recompresses, and appends
the archive (still 0x72800 bytes smaller than retail's). Wrench route: the
bank `build/sign_bank` overrides class 1891.

**The black band (found and fixed on the way).** The first builds drew a
black band over the top of the screen on Kalebo III and stopped presenting
frames. Bisected in PCSX2: retail's class and a plain wrench rewrite of it
draw; any single packet from wrench's mesh builder stalled the frame; the
same class with only its colour multipliers' padding zeroed draws. The
fork's writer filled that padding with 0x80 (retail: zeros), and R&C1's
vertex pipeline also runs the trailing records, which read it. Fixed in the
fork's writer (wrench commit 6f245a34), which also gives the Charge Boots
class retail-style padding.

**Verified.** In PCSX2 on the owner's Kalebo III save: GADGETRON all the way
round as the ring turns, sky intact, 50 FPS; close up and far away (owner).

## Oltanis keeps its lightning (owner's extra item, 2026-10-21) — fixed; working per the owner

**Retail's bug.** Oltanis's lightning strikes and their thunder come from
one moby of the level, `func_L14_002EE6E0` (OpenRAC's
CameraIntroController, decompiled in
`src/overlays/l14_oltanis/vendor_002E0538.c`; NTSC `FUN_L14_002ed280`).
The same moby plays the arrival cutscene. Its state byte (moby+0x20):

- 0: set up (clears the strike timers), go to 1;
- 1: wait while `D_L14_0015F6A8` is set; then, if the cutscene has not
  been seen (byte `0x13D4F8`, part of the saved game), start cutscene 0,
  mark it seen, hide the ship (Ship_ReleaseCurrent) and go to 2;
- 2: when the cutscene ends, show the ship again (ShowTrackedMoby), go to 3;
- 3: every few seconds pick a visible point of its path, build a bolt with
  three branches (LightningArcUpdate, `func_L14_002EE990`), play the
  thunder (PlayGroupSound on the first frame) and fade it out.

When the seen flag is already set, state 1 simply returns, every frame, so
the moby never reaches state 3. The lightning only runs on the visit that
plays the cutscene; after a death, a load or any later trip to the planet
the sky stays quiet for the rest of the game.

**The patch.** `tools/overlay_patch.py` feature `oltanis_lightning`
(default), level 14 only, two words in state 1's flag test:

| Address | Retail | Edition |
|---|---|---|
| `0x2EE780` | `bnel $3, $0, .L002EE964` (to the exit) | `bne $3, $0, 0x2EE79C` |
| `0x2EE784` | `lq $22, 0x90($sp)` (likely slot) | `addiu $2, $0, 3` |

`0x2EE79C` is the function's own `sb $2, 0x20($22)` (state 2's store, in
the delay slot of the Ship_ReleaseCurrent call) followed by
`b .L002EE960`, the exit that restores every register. So a seen cutscene
now sets state 3 and returns; the next frame starts the strikes exactly as
after the cutscene. The new delay slot also runs when the branch is not
taken, where it is harmless: the cutscene call that follows overwrites
`$2`. The ship is never hidden on that path, so it needs no showing. The
tool checks both retail words and the store and branch it jumps to.

**Verified.** The patch applies to the retail image (2 words, 1 sector) and
is in the built image at the addresses above. The owner confirmed it
working in game (2026-10-21).

## Movie volume (owner's extra item, 2026-10-21) — working per the owner: prerendered and in-level cutscenes, the pause menu's and the title screen's pages

**The request.** Movies (in-level movies, the prerendered cutscenes, the
Goodies movies) follow the Sound effects volume; the owner wants a slider of
their own on the Sound page. Bar colour: orange, the owner's pick of four
previewed (orange, red, purple, gold) next to the retail green and blue.

**Why a separate level is possible.** A movie's sound is a 989snd movie
stream in volume group 5 (`audioDecCreate`: `snd_InitMovieSound(0x400,
0x1000, 0x400, 0, 5, 3)`), and nothing else plays in that group: bank sounds
use groups 0 and 4, music and dialogue streams 1 and 2 (OpenRAC
`docs/engine/systems/AUDIO.md`). The game keeps six group levels in its mixer
(`D_0013E650` + 0x48..0x5C: sound effects x 8/10, music, music, x 7/10,
x 7/10, and sound effects whole for group 5) and sends them with
`snd_SetMasterVolume` (`func_0012E348`, core) from exactly three places, each
once for group 5: `Sound_InitState` (`func_0022DBE8` + 0x164), the per-frame
`sound_update` (`func_0022DD68` + 0x364) and the end of the movie loop
(`func_0023B740` + 0x3B0). The movie loop itself does not run the sound
update, so the level a movie plays at is the one the last frame sent.

**The patch.** `tools/overlay_patch.py` feature `movie_volume` (default), 5
words per level:
- the three calls go to `ee_movie_group_volume` (`src/movie_volume.c`), which
  sends the movie volume for group 5; the tool checks each site's
  `addiu $4, $0, 5`;
- the Sound page's slider widget (level data; `tools/gen_menu.py` finds it on
  the page by its input and draw words, `func_0021DB30` and `func_0021DE08`)
  gets the level's stubs in `src/movie_hooks.s` (`ee_sound_input_NN`,
  `ee_sound_draw_NN`), which pass the level to `ee_sound_input_c` and
  `ee_sound_draw_c`: retail's Pause_SoundOptionsInput and DrawSoundMenu
  (OpenRAC `src/game/pause.c`) with four rows: Sound effects, Music, Movie
  volume, stereo/mono. Rows sit at fifths of the panel's height instead of
  quarters; the panel needed no change. Retail's input also copies a per-row
  description id when the widget has flag 0x20, which the Sound widget does
  not have; that path is left out.

**The bar.** Icon `0xE99E` (the slider icon) has the green bar as frame 8 and
the blue as frame 9: two images under one palette page (20). The orange bar
is a new icon `0xE99F` (`EE_ICON_MOVIE_BAR`) of one frame: the green bar's
image with a palette of its own, palette 20 with the bar's entries turned
orange (`tools/gen_hud.py`: each entry keeps its place in the white-to-green
fade, measured by its red channel, between orange (236, 112, 0) and a warm
white (234, 228, 214)). `src/hud_icons.c` inserts that palette page at the end
of bank 1's palette range at every level load, as it does the Charge Boots'
image pages (later palettes, their frame references and the range ends move
by one), and points it at the palette after `LinkHudBank(1)`.

**Saving.** Retail saves the three sound settings in every save file (save
blocks 0x22-0x24); loading a save applies them, and the new-game reset
(`func_00209DC0`, which rebuilds the state from the disc's initial state)
keeps the current ones. The movie volume is a u16 at `0x141A62`
(`EE_SETTING_MOVIE_VOLUME`), in the saved statistics block's spare bytes
after the quick-select pages (see q2: retail never touches them, so a retail
game keeps and re-saves it), as volume + 1, 0 meaning none. The segment keeps
the session's value: a save's replaces it; where the save has none (a retail
save, or the reset just zeroed the block) the session's is written back, as
the reset keeps retail's volumes. Before any is known (power on, then a save
without one) it is the save's Sound effects volume, so movies start as loud
as they were. The challenge-mode carry-over keeps it with the pages
(`ee_qs_carry`).

**Not covered (first round; the second round covers it).** The title
screen's own program (the frontends, see q4) is not patched: its movies (the
attract movie) follow the Sound effects volume, as in retail.

**Verified in PCSX2** (owner's Mcd003 slot 1, Veldin, 16:9 on; nothing saved):
the Sound page shows four rows with the orange bar, laid out inside the
retail panel; the save had no movie volume, so it took the save's Sound
effects volume (0x199, written as 0x19A); holding right on the Movie row
raised only it (0x3F1; Sound effects stayed 0x199); in a savestate the IOP's
989snd group table (IOP 0xD6DA0) read 0x147, 0x400, 0x147, 0x11E, 0x11E,
0x3F1: group 5 at the movie volume. Not run: a movie playing (heard by the
owner), saving and loading the setting.

### Movie volume, owner's first round (2026-10-21)

The owner confirmed the prerendered cutscenes follow the slider, and asked
for two more things: the in-level cutscenes (Goodies > In-Level Movies
replays them, per level) still followed Sound effects; and the slider should
be on the title screen's Sound page too.

**In-level cutscenes: where their sound is.** They are not movies: the
scene runs in the engine in game mode 2, and its sound is one stream on the
dialogue player (`music_start_track_by_id`, `D_001517D0` + 0x50, 989snd group
2) carrying the scene's speech, music and effects. `sound_update` has a
branch for mode 2 that mutes the music group (1) and halves bank groups 0 and
3 under the scene. Measured on Goodies > In-Level Movies (Veldin 2, "Hey,
what the...?"): mode 2, the dialogue and music players both streaming, the
music group at 0. Retail sets group 2 to Sound effects x 8/10. Group 2 also
carries speech outside cutscenes (the HelpDesk voice, ids 30000+, played only
with the HelpDesk voice setting `D_0015EF1C` on; the vendor; NPC dialogue),
so the whole group cannot simply follow the movie volume.

**The rule.** While a cutscene plays, the groups retail derives from the
Sound effects volume take the movie volume instead: group 0 and 2 at 8/10,
3 and 4 at 7/10, with retail's halving of 0 and 3 in that branch kept. So
the scene's stream and the world sounds under it follow Movie volume, and
everything returns to Sound effects when the scene ends. `sound_update`'s
calls, as offsets (`EE_SITE_VOL_*` in `src/modseg.h`): the cutscene branch's
groups 0 and 3 (+ 0x2A0, + 0x2B8) go to `ee_volume_cutscene`, the other
branch's group 0 (+ 0x304) to `ee_volume_play`; each records which branch
ran this frame, and groups 2 and 4 (+ 0x334, + 0x358), sent after the
branches, go to `ee_movie_group_volume`, which reads it. The sites alone say
which branch ran, so no level lookup is needed. `overlay_patch.VOLUME_SITES`
lists all eight calls with the instruction that loads each group, which the
tool checks.

**The title screen.** Its two programs (the boot executable after power-on,
frontbin after quitting a level; see q4) carry their own copies of the Sound
page, its widget (`0x1D18F8` in both, executable data), the sound functions
and the HUD loader. `tools/gen_frontend.py` finds them (frontbin's by masked
code match, its draw helpers from the jal targets of its own copies of
Pause_SoundOptionsInput and DrawSoundMenu) and patches, in both: the eight
volume calls, LoadHudBanks' header copy and bank link (so the orange bar's
icon is there; `src/hud_icons.c` tells the loaders apart by return address),
and the widget's input and draw words (stubs 19 and 20 in
`src/movie_hooks.s`). The C takes the program's number, 0-18 a level, 19/20
the title screen, and picks the functions from the level tables or
`ee_fe_sound_fns`. "Movie volume" comes from the edition's string table
directly (`ee_msg_string_edition`), so it needs no text hook on the title
screen. 16 words in the boot executable, 12 in frontbin.

A value set on the title screen behaves as retail's volumes do: loading a
save applies the save's (if it has one), a new game keeps it.

**Verified in PCSX2** (owner's Mcd003 slot 1, Veldin 2; nothing saved, card
untouched; group levels read from 989snd's table in IOP RAM via savestates
deleted after): the title screen's Sound page shows the four rows with the
orange bar; Movie volume lowered there to 0x286 with Sound effects at 0x400,
groups 0-5 read 0x333, 0x2CC, 0x333, 0x2CC, 0x2CC, 0x286. Loading slot 1
applied its own values (movie 0x6D, sound effects 0x20E); in play the groups
were retail's (0x1A4, 0x400, 0x1A4, 0x170, 0x170) with 0x6D for movies;
during the replayed scene (mode 2) 0x2B, 0, 0x57, 0x26, 0x4C, 0x6D, all from
the movie volume; after it, back to retail's. Not run: hearing them.

## x5: L2 and R2 do nothing as Clank (2026-10-22) — fixed; working

**What was wrong.** With Strafing on, holding L2 or R2 in a Clank section
switched on the strafe camera, though Clank cannot strafe (the strafe's
movement hooks sit in Ratchet's movement blocks only). Clank's sections run
the same pad parse and the same follow camera as Ratchet's, and the camera
patch (`strafe_camera`) keys on `ee_strafe_held` alone.

**Fix.** The game marks who is played in the hero's vehicle mode byte
(hero + 0x20A4, NTSC `hero.vehicle_mode`: 0 Ratchet, 1 Clank, 2 Giant
Clank; set by NTSC `FUN_L00_00210a08` on entering a Clank section, read by
`hero_set_state` to pick Clank's animations). `ee_pad_parse_c` leaves
`ee_strafe_held` and `strafe_grace` at 0 while it is 1 or 2, and still
clears L2 and R2 from the pad, so as Clank or Giant Clank the triggers do
nothing at all. With Strafing off nothing changes: L2 and R2 reach the
game as in retail.

## q4: the weapon reticles keep their shape in 16:9 (2026-10-22) — fixed, measured in PCSX2; working

**What was wrong.** In 16:9 the weapon reticles (the Blaster's red aim ring
and green target ring, the RYNO's and the others) came out a third wider
than tall. A weapon's update queues a reticle each frame
(`func_L00_001EE2E0`, NTSC `FUN_L00_001edf60`: a world point or none,
colour, scale, effect texture, rotation mode; three at most), and DrawWorld
draws the queue after the particles (`func_001EE6E0`, named
DrawQueuedGlows in OpenRAC): each world point is projected to the screen
(no point: the screen's centre) and `func_001EE3B0` (named
DrawFlareSprites) draws the reticle there as square sprites of 40 x scale
frame pixels (`func_001F5E60`). The point comes from the 16:9 view and is
right; the square was not squeezed, so the stretched screen widened it.

**Fix.** The per-reticle call (`func_001EE6E0` + 0x118, every level) goes
through the bracket stub `ee_ws_br_reticle` (site 14), and the sprites it
writes to the VIF chain are squeezed by 3/4 about the reticle's own centre
rather than the screen's: `$f12` is its x in pixels from the screen's left
edge, which the sprite routine turns into 12.4 as `SCREEN[4] + x * 16`
(less half a pixel), so the squeeze's centre is the same. `squeeze_x` now
pulls toward `ws_centre`, the screen's centre except during this bracket.

**Measured in PCSX2** (Mcd001 slot 1, Quartu; the Blaster equipped by
writing its id, 0x0F, to the hero's pending item; first-person aim with
L1 held, hero state 30, which draws the red reticle at the screen's
centre; 16:9 toggled over PINE, nothing saved): the reticle is 138 x 114
pixels in 16:9 against 183 x 114 in 4:3, width ratio 0.754, height and
centre unchanged. Off-centre reticles (the green target ring on an enemy,
the third-person auto-aim ring) tested in game too.

## q4: the turrets' HUD keeps its shape in 16:9 (2026-10-26) — fixed, measured in PCSX2

**What was wrong.** In 16:9 the HUD of the turrets Ratchet mans on Batalia
and Hoven came out a third wider than tall, its radial health dial an
ellipse. The turret draws it from a draw callback it registers every frame
while manned (AddDrawCallback), not from a HUD slot, so nothing squeezed it.
On Batalia the cannon's update (`func_L08_002E16A0`, class 440) registers
DrawCannonHud (`func_L08_002E0258`): a radar of the targets at the bottom
right (centre +180, +140 from the screen's centre), the 32-segment health
dial at the bottom left (-180, +140; segments from radius 40, coloured from
red through yellow to green by health / 200) and two needles at the centre
that turn with the barrel's yaw x 4 and pitch x 8. On Hoven
`hoven_turret_update` (`func_L12_00304920`, class 1267) registers DrawGauge
(`func_L12_003055F8`): the same dial (-192, +148) and needles, no radar.
Gaspar's turret (`func_L09_00306030`) has no such HUD: it queues a weapon
reticle only, which the reticle fix already squeezes.

**Fix.** These are handled like the ship levels' HUD, which is drawn the
same way: the registration's lui/addiu pair now names `ee_ws_br_hud_8` /
`ee_ws_br_hud_12` (site 32 + level, `callback_hud` in src/widescreen.c,
`CALLBACK_HUD_SITES` in tools/overlay_patch.py), and the drawing is squeezed
with each draw call moved by where it sits (CHAIN_AUTO): the dial and the
radar go out to the 16:9 corners as the HUD slots do, the needles stay
centred. The ship HUD's names (`ship_hud`, `ee_ws_br_ship_NN`,
`SHIP_HUD_SITES`) became these, as the mechanism is no longer ship-only;
the patch check now compares the old lui/addiu immediates with the
callback's own address, since Batalia builds it in `$v1` (one lui in a
branch's delay slot) rather than in `$a0`.

**Measured in PCSX2** (16:9 toggled over PINE with the turret manned,
nothing saved; Batalia from Mcd003 slot 1, Hoven from slot 3, a fresh
Challenge run whose turret is not yet done): the dial's frame is 405 pixels
wide in 16:9 against 541 with the setting off, ratio 0.749 on both planets,
height unchanged (Hoven 333 against 338, Batalia the same by eye in
crops); Batalia's radar 405 against 541 too. Each sits 0.75 of its 4:3
distance from the screen's edge, less EDGE_OFFSET's 2-pixel margin. The
ship levels' HUD shares the change of names only; not re-tested in game.

## rz6/rz2: the title screen's Goodies menu, unlocked by beating Drek, and the Randomizer pages (2026-10-23) — confirmed working

**What it does.** The title screen's start menu gets a fourth row, Goodies,
under Options, once the game has been beaten: Drek defeated in the edition,
or a Challenge Mode save on the memory card (a save whose completion count
`0x15EF20` is above 0, the Load Game list's "R" badge), or a Randomizer
save on the card (a slot with a Randomizer record, the green R), whether or
not that seed was finished. Any one is enough, and nothing announces it.
Locked, the menu is retail's three rows. The row is the randomizer's entry
point and does nothing yet when selected. It is not the pause menu's
Goodies. Code: `src/goodies.c`.

**Where the flag lives.** The save directory `BESCES-50916RATCHET` holds
`save0.bin`-`save4.bin` (slots 1-5) and a 15360-byte file named like the
directory. Retail writes that file once, as it creates the directory
(MemCard_UpdateState `func_00209E68` state 10: a RAM dump from
`0x15EE84`), and never reads it again: the directory check only wants it
listed. The edition keeps a 16-byte record in its tail (offset `0x3BF0`):
magic `EEDG`, version 1, flags (bit 0: Drek beaten) and the game's save
checksum (`memcard_Checksum`, `func_0020BB10`) over the first 12 bytes;
anything else there reads as no flags. The 2002 game neither reads nor
rewrites it, except when it re-creates the whole directory, which loses
every save too.

**Setting it.** Drek's update (FinalBossUpdate `func_L18_002F4050`) ends
the fight's last phase (state 0x1B, phase 0xB, after the ending's movie) by
calling the pause entry `func_00219C70` with 0x21, which opens the choice
between going back in time and Challenge Mode. That call runs once per win
on either choice, before the time warp restores the pre-fight snapshot or
Challenge Mode resets the game, so no saved byte could keep a flag set
there. Feature `goodies` (tools/overlay_patch.py, level 18 only) sends it
to `ee_drek_beaten`, which writes the record at once and opens the menu as
retail does. Without a card the flag stays in RAM and is written at the
next start menu that finds one.

**Reading the card.** The title screen reads no slot until a Load or Save
page opens, so the edition reads the card itself: the record, then the first
0x40 bytes of each save (two blob sizes, the game blob's {length, checksum},
then records {id, size, data} from the save block table at `0x1A05C0`;
record 2, the completion count, sits at file offset 0x30) and its Randomizer
record. It uses retail's libmc wrappers (open `func_001238B0`, seek
`func_00123AC8`, read `func_00123C30`, write `func_00123D48`, close
`func_00123A10`, sync `func_00123F30`). The scan runs in the background
while PRESS START shows, so the start menu opens with its answer ready (see
the next section). The game's card machine, MemCard_UpdateState
(`func_00209E68`, record `D_0013D390`), polls the card all the time on the
title screen, one command at a time: a card check (sceMcGetInfo, states 0-1),
then ten frames in state 2 with no command running. Where the edition reads
at once (the start menu with a scan left to finish, a pause page, Drek), it
finishes the machine's command into the machine's own result words (+0xC0,
+0xC4) and clears its busy flag (+0xD4), which is what the machine would
have done, then runs each command to its end as MemCard_CheckFreeSpace does.
It stays off the card while the machine runs a sequence of its own (state
+0xDC of 3 or more, or a request at +0xE4).

**The row.** The start menu (page `D_001D4948`) is three one-row text lists
in panels 2-4 (New Game `D_001D4A18`, Load Game, Options, 0x50 apart),
linked up and down in a loop; screens 0 and 1 hold an empty placeholder list
(`D_001CE678`, no update or draw). A page's 14 panels are mobys of class
0x472, each playing the page's sequence for it (`moby_anims`); unused panels
park. The Goodies list takes screen and panel 0, and the four rows are
centred where the three were. Pause_Open (`func_00219E90`) creates the
panels and starts them on the page's sequences, and the page switch that
follows in the same Pause_Update (`func_0021A1A0`) plays them in.
Pause_Update's call of Pause_Open (+0x120) in the boot executable and in
frontbin goes to `ee_title_menu_open_19/20` (tools/gen_frontend.py
`goodies`), which checks the card, runs Pause_Open on the retail page, then
installs the sequences and links the row in. gen_frontend.py checks the page
layout in both title programs at build time.

**The sequences.** A panel sequence is a 0x1C-byte header (a bounding
sphere {x, y, z, r} in record units, the frame count at +0x10) and frame
pointers; a frame holds a record {x, y, z, joint} per joint, joint 0 the
panel's centre (x depth, y across, z up), 1-4 its corners. With the row
shown, the class's sequence table points at copies: the rows' own (16, 17,
18) raised by half their spacing; Load Game's lowered a row below Options as
id 218, which no page plays, for the Goodies row; and, for the pages the
rows open, whose panels 2-4 start where the rows rest and end in their own
layout, copies raised at their first frame and tapered to retail at their
last. Their panel 0 is a title box sliding in from the side on Load Game
and New Game (sequence 196), which then starts from the Goodies row instead
(all records tapered), and parked on Options, which plays 218 and slides the
row out and back in. Going back, the switch plays the leaving page's
sequences backwards, so every round trip ends where it began. Locked, the
table is put back. A moby copies its sequence's bounding sphere when the
sequence starts (moby + 0xF0, a quadword load) and the panel's frame draws
only while that sphere is where the panel is: each copy's header sits on a
16-byte boundary and its sphere moves with the panel's centre (half of it
for a taper, with the radius grown by the other half and by any change of
the corners). A copy whose sphere stays behind, or whose header is not
16-byte aligned, shows its box without the gold frame (in 16:9 first).

**The pages behind it.** Goodies opens a page made from the title
screen's Options page (title box, list, "Select / Exit" box) with one row,
Randomizer; that opens another with New Game and Reuse Seed. New Game opens
a copy of retail's New Game page through the same game-mode freeze retail
uses, with Triangle back to the Randomizer page (the Randomizer save type
comes later). Reuse Seed is the Video Options page's layout with the "Exit"
box alone: its centre box's update is the edition's, and each press of
Cross, Circle, Square, L1, R1, L2, R2 or a D-pad direction adds that
button's symbol (up to 15); Triangle empties it and goes back. The pages
are copies of the title screen's records made as the start menu opens, so
they use each title program's own box functions.

**Their boxes.** The list boxes are one row (half height 1250) and two rows
(2100) high, against the Options list's 3770 for three. Every switch
between the Goodies pages changes the boxes the way the Options page's
sub-pages do (Language, Video): retail's sequence 195, the Video Options
prompt shrinking and growing in place, gives the timing, and
`morph_sequence` builds a box going from one layout to another on it: the
corners shrink to about a fifth of the old size over the first half, grow
to the new size over the second, and the centre moves between them. 7
frames over the switch's 12 ticks, as retail's (measured over PINE). Built
this way: start menu rows to Goodies, Goodies to Randomizer, Randomizer to
the Video Options layout for Reuse Seed (ids 216, 217, 211; 3, 83, 138;
139, 140, 141, which no page plays); going back plays them backwards. The
Randomizer's New Game plays copies of retail's New Game sequences that
start from the Randomizer page's boxes (183, 184, 174, and its title box
retail's own as 173).

**The seed box's symbols.** Each takes the shoulder buttons' width
(advance 25), so fifteen always fill the same space. The menu font has no
D-pad glyphs and its face buttons are narrower: tools/gen_glyphs.py draws
the D-pad's four arms (codes 0x1A-0x1D: pentagons pointing at the pad's
centre, shaded like the face buttons) and copies of Cross, Circle and Square
moved to the shoulder buttons' centre (0x02-0x04, which no string uses;
codes below 0x20 draw as untinted button sprites) from the disc's fonts at
build time. The seed box writes them into the unused corner of the three
sheets (u 0xD0-0xFF) and their metrics records, which the title screen's
draw passes upload from EE memory each time.

**Verified in PCSX2** on copies of the memory cards: Mcd001 (Challenge Mode
saves in slots 3-5) shows the four rows centred, Goodies taking the game's
highlight and looping with the others, all with their gold frames, in 4:3
and in 16:9 (switched on from Options > Video, as well as before the menu
opens); Load Game, New Game and Options > Sound open and close with every
box ending where it began, and a capture of Load Game opening shows the
boxes morphing into its layout without jumps. A copy with every save's
completion count set to 0 (and its checksum redone) shows retail's three
rows at retail's heights, with the class's own sequences. On a copy of
Mcd003 with no Challenge Mode save, Drek's moby was put into its last phase
over PINE in a Veldin 2 save: the hook wrote the record (the file's last 16
bytes changed, no save did), the game's own choice screen opened, and the
title screen then showed the row from the record alone, after power-on and
after quitting a level. The fight itself and both choices after it are
untested, as is real hardware. The Goodies pages, the box changes, the seed box's
symbols, its limit and its emptying on Triangle are seen in PCSX2.

### rz6: the start menu opens without waiting for the card (2026-10-24)

The start menu used to read the card when START was pressed: the record and
five save files, up to 34 libmc commands each waited for in turn, with no
frame drawn meanwhile. On PCSX2 that is a pause of about half a second
before the menu appears.

The title screen's main loop (`func_001EBB48` in the executable, frontbin's
copy found by its calls of PutDrawBufferLarge and Menu_RunStateHandler on
either side) runs the card machine once a frame. Feature `goodies` sends
that call to `ee_title_card_19/20` (tools/gen_frontend.py), which runs the
same scan one command per frame: it issues a command only while the machine
sits in state 2 with no command or request, and skips the machine's turn
while its own command runs, since libmc runs one at a time. It runs only
while the start menu is closed (Pause_Update's update count at
`D_001D5F70 + 0x110` has not moved since the last frame): the menu's pages
ask the machine for sequences of their own, and New Game and Load Game leave
the title screen through loops that run the machine directly. The results
stand until the card changes: the slots' summary, the free space at
+0xC or the machine's last card check at +0x1C (0: the same PS2 card) differ
from the scan's start. A command whose result another sceMcSync caller took
is run again.

When the menu opens, a finished scan of the same card is used as it is; a
scan PRESS START did not finish is finished there, at once, as before. The
pause pages' rescans run the same steps at once. `ee_debug_card` counts the
title loop's frames, the commands the background issued, the scans finished
and the commands run at once (PINE).

**The overwrite question's box (2026-10-24).** The confirm page's panel
sequence takes the name box to the overwrite question's box, and plays
back to the name box on No. Stretched throughout (the first build's best
effort at continuity) the question ran down over the Yes/No prompt box;
not stretched at all, the name box came back a line short after No (the
owner's reports). The copy now stretches its first frame, the name box,
and fades the stretch out to nothing at its last, the question (a
stretch of -1 in raise_sequence, measured at the sequence's first frame).

**Verified in PCSX2** on copies of Mcd001 (Challenge Mode saves) and
RCEE-NO-CM: the background scan takes 29 commands and is done about 1.5 s
after the title screen appears; START then opens the menu with no card
command (Goodies shown on Mcd001, absent on RCEE-NO-CM), and so does START
again after Triangle back to PRESS START. Pressing START within the first
half second of the title screen finishes the scan at the menu, with the old
pause. Load Game reads the card normally after the scan. Real hardware and a
card swapped on the title screen are untested.

**A scan publishes when it finishes (2026-10-24).** The scan read straight
into the slot results and cleared them at its start, so a scan begun while
a save page kept the card busy stalled with the results empty: after a
valid Reuse Seed code the Randomizer's New Game page showed no green R, nor
did New Game or Load Game, until PRESS START finished the scan (the owner's
report). A scan now reads into a staging copy and publishes it into the
results (slots, rz_saves, card_flags) when it finishes, so the pages keep
showing the last scan meanwhile.

## The Future layout's HelpDesk lines, and the strafing help (2026-10-23) — confirmed working

**What it does.** With Control layout set to Future and the game in English,
the HelpDesk speaks new versions of the lines that name a button Future
moves, cut from the game's own lines: the Bomb Glove, Comet-Strike, the Boost Jump, both
Stretch Jump lines, the four Power Slam lines, the Thruster-Pack's hover and
strafe lines, the Hydro-Pack, the Pyrocitor, the Morph-o-Ray and the Tesla
Claw. Classic, and every other language, keep retail's lines. So do, in
both layouts, the ship flights' lines (retail 85 and 86) and the
hoverboard's (131): Future does not change those controls. And the first
time a save switches Strafing on in Options > Controls, going back to the game opens a
HelpDesk popup with its own line: "Try using the L2 or R2 button with the
left stick to strafe" (in Future "the L2 button", with its own line:
Future strafes on L2 alone), in the game's five languages (the French,
German, Spanish and Italian text unchecked so far), spoken in English. It
shows once per save.

**How the game plays a HelpDesk line.** A line belongs to a string of the
loaded text table (D_0015F780; entries {text, id, voice, 0}). When a help
popup opens, Help_Update (func_001FE6C0) queues voice + 30000 on the
dialogue player (D_001517D0 + 0x1C), and music_start_track_by_id
(func_002167C0) hands ids from 30000 to Music_PlayId30000 (func_00216528),
which streams the VAG whose first sector is the word at 0x11C278 + id * 4 +
language * 600: the table of contents' help-audio group (+ 0x1AB8, copied to
0x137C80 at boot), 150 slots per language in language order (0 English,
1 none, 2 French, 3 German, 4 Spanish, 5 Italian). Language 1's block is
empty on the disc, and English ids 150-299 read it. While a line plays,
Help_Update keeps the popup open as long as the playing id is its entry's
voice + 30000.

**The lines as cut lists (audio/helpdesk.json, tools/helpdesk_recipes.py).**
Every new line is pieces of the game's English lines joined with short
crossfades ("R1" from the Comet-Strike line in the Pyrocitor's, and so on),
made in DaVinci Resolve. That audio is the game's, so the repository keeps
none of it: audio/helpdesk.json holds each line's slot, its use and its cut
list (per clip the source line's slot and name, where it sits, where in the
source it starts and how long it plays, in frames of 1/24 s, and the
crossfade halves on either side). tools/helpdesk_recipes.py reads the cut
lists from the timelines Resolve exports (.drt: a zip whose SeqContainer XML
lists the clips and their "Cross Fade 0DB" transitions, which are linear and
centred on the cut). Rendered from the decoded originals, every clip matches
the audio Resolve exported at 44-60 dB once Resolve's resampling delay
(11.9 samples) and its placement on a 48 kHz grid (within a sample) are
allowed for; levels are the game's own throughout.

**Building them (tools/gen_helpdesk.py).** The build reads the source lines
from the player's disc (the help-audio table's first sectors, then each
VAG), decodes them (sample for sample as OpenRAC's decoded dump), joins the
clips, fades the line in over 2 ms and out over 12 ms, and encodes a VAG in
the format of retail's: VAGp version 0x20, 44,100 Hz mono SPU-ADPCM, a
0x30-byte header, a zero first frame, the last audio frame flagged 1 and a
flag-7 end frame, zero-padded to whole sectors. Each 28-sample frame takes
the filter and shift whose decoded samples come closest (trying, per
filter, the shift the frame's range needs and its two neighbours); on these
lines that gives the same error as trying all 65, at 36-55 dB. It also
writes build/modseg/gen_helpdesk.c, the slot table the C code reads, so the
slots are listed once. Results are cached by a hash of the cut list and its
sources: the first build takes about 40 s.

**The lines on the disc (tools/splice_helpdesk.py).** The step puts
build/helpdesk's files in new sectors at the image's end, in place of the blank margin the earlier steps leave and
followed by a new one, writes their first sectors into their slots of the
table, and grows the volume size. tools/install.py runs it last.

| Slot | Retail slot | Line |
|---:|---:|---|
| 150 | 0 | L1_bombglove |
| 151 | 9 | L0_wrenchthrow (Comet-Strike) |
| 152 | 21 | L3_highjump (Boost Jump) |
| 153 | 23 | L3_longjump (Stretch Jump) |
| 154 | 61 | L11_thrusterpack (Power Slam) |
| 155 | 78 | General_pyrocito |
| 156 | 94 | L5_longjump (Stretch Jump) |
| 157 | 108 | L11_thrusterpack (Power Slam on switches) |
| 158 | 133 | L18_thrusterpowe (Power Slam the button) |
| 159 | — | General_strafe (the strafing help, Classic) |
| 160 | 109 | L12_hover (the Thruster-Pack's hover and strafe) |
| 161 | 110 | L12_straferemind (strafe while hovering) |
| 162 | 120 | General_hydropac (the Hydro-Pack's jets) |
| 163 | 122 | L14_morpharay |
| 164 | 129 | General_tesla |
| 165 | 140 | L18_powerslam1 (Power Slam) |
| 166 | — | General_strafe_f (the strafing help, Future) |

**Future's lines (src/helpdesk_voices.c).** Each frame, after the prompts,
the pad hook brings the loaded table's voices in line with the layout: in
Future and English, entries with voice 0, 9, 21, ... take 150, 151, 152,
...; otherwise they take retail's back. The entries are found again whenever
the table, its size or one of them changes (a table loaded again comes back
with retail's voices), so the level's table and the pause menu's both
follow. Changing the entry rather than the queued id keeps Help_Update's own
comparison true, so the popup stays open for the whole line.

**The strafing help (src/strafe_help.c).** Entering the pause menu (game
mode 3) notes the Strafing setting; returning straight to play (mode 0)
with it now on and the help not yet seen makes the help pending until the
HelpDesk is free. help_request (func_L00_00203F20) takes a string id and a
slot of the saved help records (D_00141A68, 148 records of {u16 count, u16
best time, u32 level bits}), and Help_Update then looks the id up in the
loaded table. The edition's string is in no level's table, and a level's
table cannot grow, so for the length of the popup the table is a copy with
one more entry: the string from src/text.c in the game's language and the
layout's wording, with voice 159 (166 in Future) in English and none
otherwise. D_0015F780
and the count (help state + 0x2C) point at the copy and are pointed back
when the popup is over. The pause menu keeps them across a pause
(MenuTextBank_Load saves both, MenuTextBank_Restore puts them back), and a
level load replaces them, after which the copy is let go. Help_Update starts
nothing until the player has first moved in the level (help state + 0x30).

The request names record 104: no English line has that slot, no retail code
requests or reads it, and it is empty in every save checked. Retail could
still name it from level data, so its eight bytes are kept before the
request and written back once the popup is over, and the save keeps
retail's record. "Seen" is bit 0 of 0x141A65, a spare byte of the saved
statistics block after the control layout, which retail keeps and re-saves
without reading. It is 0 in a retail save and after the new-game reset. A
save loaded from the pause menu with Strafing already on and the help never
shown counts as switching it on.

**Tested in PCSX2** on a Veldin 2 save (a copy of the memory card), Strafing
switched through Options > Controls: off and back on, resuming, opened the
popup with the Classic wording and its glyphs, the dialogue player streamed
id 30159 for the line's length, record 104 and the table were back as
before the moment it closed, and the seen bit was set; switching off and on
again showed nothing. With the HelpDesk's Voice and Text off (that save's
setting) the popup runs silent and undrawn, as retail's do. In Future the
wording names L2 alone, and the level's Pyrocitor and Power Slam entries
carry voices 155, 157 and 158 (back to 78, 108 and 133 in Classic); the
Pyrocitor popup, requested over PINE, streamed slot 155. A pause during the
strafing popup keeps it open after resuming, and the table goes back when it
closes. The seen bit was cleared over PINE between runs. With slots 160-166
added, a fresh copy of the save in Future gave the Hydro-Pack, Tesla Claw
and fourth Power Slam entries voices 162, 164 and 165 (retail's again in
Classic), the Tesla Claw popup (requested over PINE) streamed slot 164, and
switching Strafing on through the menu played the Future line, slot 166,
with no PINE writes. Not tested: the
lines in other levels and in normal play, the pause menu's table, other
languages, a save made and reloaded, hardware, and how the lines sound.

## rz1/rz2: the Randomizer's logic, seed codes and saves (2026-10-23) — working in PCSX2; awaiting owner test

**What it does.** The Randomizer pages behind the title screen's Goodies row
now make Randomizer saves. New Game there creates a save with a seed and a
layout: which of the 94 checks (54 infobots, gadgets, weapons and vendor
entries, 40 Gold Bolts; with the Charge Boots in the build a 95th, an extra
vendor entry on a seed-chosen planet) holds which of the 94 (95) items.
Reuse Seed takes a nine-press code and makes the same game again. A
Randomizer save shows a green R where Challenge Mode's R goes on the New
Game and Load Game lists, and in the box naming its planet ("Kyzil Plateau
/ Veldin") a third line, "Seed" and the code's nine buttons, the box
stretched down by a line to make room. The grants (rz3), the
Charge Boots as an item sold by the bonus vendor entry (rz4, rz5) are
built since 2026-10-24; the vendors' mystery icons (rz4) are not. Code:
`src/randomizer.c` (logic), `src/randomizer_save.c` (the save),
`src/goodies.c` (the pages), `tests/randomizer_test.c`.

**The logic (rz1).** Panda291's R&C1 Archipelago world (worlds/RAC1:
data/Items.py, data/Locations.py, Logic.py, ItemPool.py), transcribed check
by check: every planet gated by its infobot, Novalis the start and the Bomb
Glove the starting weapon, Drek the goal and not a check. The 56 logical
items (18 infobots, 38 gadgets and weapons) are the bits of one u64; a
check's rule is "every bit of `all`, one bit of each `any` group", the
groups being his ORs (improved jump: Heli-Pack or Thruster-Pack; explosive:
Bomb Glove or Devastator; long range: Blaster, Devastator, Visibomb or RYNO),
and vendor entries over 7,500 bolts want the Metal Detector as he has it.
The fill is Archipelago's own assumed fill (fill_restrictive), which his
rules were tested with, rather than the forward fill proposed in the HQ
pack: the 36 progression items (17 infobots, the 19 gadgets and weapons his
classification marks progression) are placed one at a time in random order,
each into a check reachable with the items still to be placed plus the
start's, so no item ends up behind its own lock; the other 18 weapons and
gadgets, the 40 Gold Bolts and the Charge Boots scatter over what is left.
A sweep from the start then collects everything reachable and confirms
every check and Drek's rule, and a seed that fails it (none did) fills again
from the next state of its generator, so a seed always gives the same
layout. The generator is a 32-bit xorshift over a splitmix scramble of the
seed and the attempt. The bonus vendor check's planet (1-18) and price
(2,500 or 5,000) come from the seed too; its only rule is the planet's
infobot. The Charge Boots are a dead end nothing needs.

**Seed codes.** Nine presses of eleven buttons, as digits 0-10: Up, Right,
Down, Left, Cross, Circle, Square, L1, L2, R1, R2. The first eight are
seed * 64 + weapon mode * 16 + logic version in base 11, most significant
first: 4 bits of version (RZ_LOGIC_VERSION, 5; bump it on any change to
rules, pool or algorithm), 2 bits reserved for the starting weapon modes
(only vanilla is implemented, any other is refused), 3,349,357 seeds. The
ninth makes 1 * d0 + 2 * d1 + ... + 9 * d8 a multiple of 11, which catches
every single wrong press and every swap of two neighbouring presses (the
weights are distinct and consecutive mod 11). The same code gives a
different layout with and without the Charge Boots, as decided.

**The save (rz2).** A save file is {game blob size, level blob size}, the
game blob, then twenty level blobs (memcard_MakeWholeSave, func_0020BA00),
one per entry of the level save table D_001A08C0 and per level page, the
per-level records being arrays of twenty. The game has nineteen levels
(0-18): block 0xBBA, a level's 0x800 bytes of moby state, is read at
D_00141FC0 + (level << 11) for the current level only (the save's
Menu_ReadSector, the load's func_002083E0), so the twentieth page,
0x14B7C0-0x14BFBF, is 2 KB the 2002 game writes and reads back without
looking at. The Randomizer's record is at its start (EE_RZ_PAGE,
EE_RZ_RECORD_SIZE 160): magic `EERZ`, size, record version, flags (bit 0:
the Charge Boots pool; bit 1: the bonus entry listed once), the seed, the
logic version, the weapon mode, the bonus check's planet and price, the
check count, the item of each check, the checks collected (a bit each), the
Gold Bolts received, the special items received, and the game's save
checksum (memcard_Checksum) over all of that; anything else there reads as
no record. The 2002 game loads such a save as a plain save (below, "A
Randomizer save in the 2002 game"), keeps the page across its own saves and sees no corruption,
since the file is the size it always is and the game's own records are
untouched. The game's full save (memcard_MakeWholeSave: the pause menu's
Save, the new game's first save) writes every page, the record's with them;
its autosave (memcard_Save, func_0020BFC8: a pickup's, a character's gift,
a Gold Bolt's, the ship's at a planet change) writes the game's records and
the current level's page only, so the Randomizer writes the record's page
itself once the record changed (rz3, "The autosaves"). Its offset in the file, 8 + the game blob's size
+ 19 level blobs + the blob header + record 0xBB9's 12 bytes + 8, is
computed from the tables (ee_rz_record_offset).

**A Randomizer save in the 2002 game.** The game blob holds the state the
player really has: the items received, the planets unlocked, the special
items' flags (the collected view is off around every save, rz3). Which
checks are collected is in the record alone. The 2002 game reads the blob as
an ordinary game and judges every giver and mission by what is owned, as one
byte means both "owned" and "this giver has given" there: a giver whose
check gave another item offers its retail reward again (Al sells the
Heli-Pack after his check gave something else), a giver whose retail reward
came from another check stays away, and missions and characters follow
story triggers reached in another order. Its Gold Bolt totals count the
spots' flags, not the Gold Bolts received. The save survives the visit: the
record's page is kept across the 2002 game's saves, and back in the edition
whatever the 2002 game gave is kept while the checks stay as the record has
them (a PDA bought from Steve there leaves Steve's check open). Showing every
collected check as given to the 2002 game would mean giving it each such
check's retail reward too, and rebuilding the real state from the record at
every load in the edition; the save keeps the real state instead. Not yet
run: the round trip (a Randomizer save saved in the 2002 game, then loaded
in the edition).

**The Seed line in a level (2026-10-25).** The pause menu's Save and Load
pages (the executable's pages D_001D1948 and D_001D19D0, relinked into each
level) share the title's name box widget (D_001D1B08) and name panel
(sequence 0x7F on both pages). The executable's data is relinked into a
level as one block, so a title-screen address keeps its offset from the
menu record (LEVEL_DATA menu_state) there (exe_data in src/goodies.c). When
the pause menu opens (the edition's pause entry hook, src/charge_boots.c),
the name box's draw goes to a per-level stub (src/rz_hooks.s,
ee_rz_name_draw_table) that runs DrawSaveLevelName and then the same Seed
line the title draws; the seed symbols get their metrics in the level's
font tables. Their pixels cannot be painted at run time as on the title
screen, since a level's fonts live in video memory only, so
tools/splice_boots.py paints them into each level's three font textures
on the disc (gen_glyphs.paint, the title's own art). The name panel is
stretched a line as on the title screen, from the draw of the front page's
first row (D_001CE938, also through a per-level stub), since the pause menu
builds its panel mobys after its entry and a panel keeps the sequence it
started with. Checked in PCSX2 on the Save and Load pages of a level.

**Starting one.** The Randomizer's New Game page is retail's New Game page
(title, the five slots, the selected save's planet picture, the card's
status text, "Select / Exit") with a copy of its slot list (`D_001D50E8`)
whose update arms a Randomizer game while it runs. Creating the save
(Menu_BeginSaveSlot, func_00227D20, or Circle's start without a card)
begins with the game-state reset from the disc's initial state
(func_00209DC0), which both title programs call through ee_fe_reset_19/20
(the 16:9 setting's hook, src/widescreen.c): once the reset is done,
ee_rz_after_reset generates the layout and writes the record into the page,
before memcard_MakeWholeSave copies the page to the card. The seed is Reuse
Seed's, or a fresh one from sceCdReadClock and the menu's tick. The
overwrite question (`D_001D51B8`) returns to the page whose list asked it:
its back pointer is set to the Randomizer's page when that list sends it
there, and to retail's when retail's list draws. The Randomizer page's own
list forgets a Reuse Seed code, so New Game from there is always fresh.

**Showing one.** The start menu's card scan (goodies_unlocked) now reads
every slot's record too, after its first 0x40 bytes, and keeps the five
results until the next start menu. The two slot lists' draw words
(`D_001D50E8`, `D_001D1BB0`, both Pause_DrawSaveSlots) and the name box's
(`D_001D1B08`, screen 3 of both pages) are pointed at the edition's in RAM
when the start menu opens (a title program loaded afresh brings retail's
words back, so they are read again): the slot draw runs retail's and then
puts EE_ICON_RANDOMIZER (16 x 16) at x 0x4E on each Randomizer slot's row,
where retail puts the Challenge Mode R, at the rows retail uses (4, then
0x30 plus 0x24 in 50 Hz or 0x1B otherwise), only while the card is idle and
a PS2 card as retail requires. The badge is the R's own frame (icon 0xE99E
frame 4) under a palette page of its own, its gold turned green at the same
brightness (tools/gen_hud.py, src/hud_icons.c, inserted after the movie
bar's palette). The pause menu's Save and Load pages in a level show the
badges too (the owner's request, 2026-10-24): their slot lists are drawn by
the same Pause_DrawSaveSlots, whose last call (DoGifPaging, func_001F4748,
inside its own paging) feature `randomizer` sends to the level's stub, and
the edition draws the badges there before ending the paging. In a level
the badges need the slots scanned: the title's scan is kept, and when the
card is idle with its summaries read (the level's copy of the menu record
has the idle ticks, LEVEL_DATA `menu_state`) and the summaries differ from
the last scan's (level and play time per slot: a save just made on the Save
page, another card, a title scan made before the summaries were read) the
slots are read again inside the draw. The Seed line shows on the pause
pages too since 2026-10-25 (the next paragraph but one). The first in-level build showed no badge (the owner's
report): the record's offset in a slot's file comes from the save layout
tables (D_001A05C0, D_001A08C0 in the executable), which each level program
has at another address, so the in-level scan read no record from any slot
(counters over PINE: the draw hooked, the card idle, one scan, no
Randomizer save). The tables are LEVEL_DATA entries now
(`save_game_table`, `save_level_table`, from memcard_RestoreGame's own
lui/addiu), and ee_rz_record_offset takes the program. The name box's draw, DrawSaveLevelName (func_00223E40),
names the planet of the focused slot list's slot from the card's summary
of it (D_0013D390 + 0x20 + 0x1C * slot, its level; -1 is an empty slot and
gets "empty") in two centred lines of the normal font at y 4 and 20; the
edition's wrapper runs it and, for a Randomizer save, adds a third line at
y 36: "Seed" and the nine symbols, centred together on the box (322 pixels
wide; the line is 279, and a translation that would not fit is drawn
smaller through the scaled font print, Font_DrawString). The box is
stretched down for that line in every sequence that plays it, its bottom
corners moved by 3/4 of its resting half height (the box is 67 pixels tall
then, against about 48): New Game's and Load Game's shared sequence 0xC7
(raised and tapered with the opened pages when the Goodies row shows), the
confirm page's 0x84 and the Randomizer New Game's copy. The stretch grows
in over a sequence whose box moves, none of it at the first frame and all
of it at the last: a page's sequence starts where the start menu's row
rests, and the switch back plays it to that frame again, so a stretch
applied to every frame left the Load Game row taller, overlapping Options,
after a visit to Load Game. A sequence whose box stands still (the confirm
page's) is stretched throughout. With the Goodies
row locked but a Randomizer save on the card, only the name boxes are
stretched. The box stays stretched while another slot is highlighted (its
third line empty), since the sequences are set as the start menu opens.

**Reuse Seed.** The box takes exactly nine presses and is just wide enough
for them (SEED_BOX_PX, 240 pixels: the list draw puts left-aligned text at
x 4, and the symbols take 25 each; the width goes into record units through
the name box's measured 322). The prompt box is the Options page's two-row
one with the edition's list: "Exit" while entering, "Confirm" and "Exit"
once nine are in. Cross then decodes them: a code that passes opens the
Randomizer's New Game with its seed through the game-mode freeze the lists
use (Freeze_Enter, func_001FBC80, mode 3, with the same bookkeeping as the
lists' action 4); one that fails its check press, or carries another logic
version or a weapon mode not implemented, empties the box and shows
"Invalid seed code" in red (the HUD's red at the menus' alpha, drawn by the
box's draw wrapper where the symbols go) until the next press, which starts
a new code. Triangle backs out at any point.

**Tests.** `bash tools/test_randomizer.sh` (gcc; WSL's where the machine
has none) builds tests/randomizer_test.c against src/randomizer.c: the
tables (54 non-bolt checks, 40 bolt spots, 11 vendor entries, every item
retail gives given exactly once but the start's two), 2,000 seeds per pool
(every layout complete, deterministic, a permutation of the pool; at most
3 fills were needed; progression items sit at check 42-43 on average of
94), and the codes (round trips over the seed range, every single wrong
press and every neighbour swap refused, other versions and modes refused).

**Verified in PCSX2** (a copy of Mcd001, Challenge Mode saves in slots
3-5; the title driven over PINE, the start menu unlocked by them): Goodies
> Randomizer > New Game on slot 1 asked to overwrite the save there, Circle
accepted, the game started, and the record was in the page (seed 2,368,050,
95 checks, the Charge Boots pool, Blarg Station's bonus entry at 2,500); its
code read L1 L2 Square Up Cross L1 Left Square R1. After power-on, Load Game
showed slot 1 with the green R and, under "Kyzil Plateau / Veldin", the
"Seed" line with those nine symbols, inside the stretched box, and New Game
the same; a save in slot 5 highlighted showed the two retail lines in the
stretched box and no third. Reuse Seed with the first two presses swapped
left the Reuse Seed page with the box cleared; with the code as shown it
opened the Randomizer's New Game, slot 2 was overwritten through the same
question, and the record it wrote was byte for byte slot 1's (the same seed,
the same items). Loading slot 1 from Load Game brought the record back into
the page from the card. Both saves list in the 2002 game's layout (the slot
list shows them as 00:00, 0 bolts, the day). Not tried: the pause menu's
Save and Load pages in a level (badges built 2026-10-24, awaiting the
owner's look; no Seed line there); a 16:9 title screen; the 2002 game
reading such a save; real hardware. The
challenge-mode carry-over resets the page, so Challenge Mode from a
Randomizer save loses its record.

## rz3/rz5: the checks give the shuffled items (2026-10-23) — working in the owner's play; owner's first round fixed

**What it does.** In a Randomizer save every check hands out the item the
seed put there and a banner names it: a gadget or weapon through GiveItem
(the ammo, the quick select, the hand), an infobot through UnlockPlanet, a
Gold Bolt into the record's count, the Zoomerator, Raritanium and Codebot
as their flag, the two Nanotech upgrades as their flag (the Items page lists
them by it) and the health maximum, and the Charge Boots as the cheat toggle
switched on. The banner is the Randomizer's own string: the check's words
around the item's name in the game's orange, by how the check is come by
(`how` in src/randomizer.c's table, RzHow): "You found the ...!" for a
pickup in the world and a Gold Bolt spot, "You got the ...!" for a reward
a character gives or sells and for a vendor entry, "You won a ...!" for a
hoverboard race's prize (text/strings.tsv 0x541D-0x541F, the item at the
@). The name is the game's own, in the game's language
(tools/gen_randomizer.py takes the item names, the special items' names
and "Gold Bolt" from the disc's text table); a Gold Bolt names its count,
"Gold Bolt (12/40)"; the Charge Boots use the edition's name; an infobot
shows retail's own banner for its planet instead ("Infobot for Planet
Oltanis acquired", every planet has one in the text table). Retail's
banner texts belong to the level they are shown on (an item's "You got the
..." is in its level's text block only), and a text not in the level's
block shows as "Paradox: This message does not exist", which is what every
shuffled grant showed in the owner's first play; the bare item names of
the second build and the retail sentences of the third were replaced by
these at the owner's request (2026-10-24). GiveItem's own banner (its call
of queue_dialogue_message, hooked in every level) and UnlockPlanet's planet banner
show the Randomizer's text while it is giving.
Each check gives once; the record keeps the collected checks and the items
received (record version 2, 160 bytes). A retail save, or a Randomizer save
whose record is missing, plays exactly as before: every hook passes the
call through when no record is in memory. Code: `src/randomizer_play.c`,
`src/rz_hooks.s`, `tools/gen_randomizer.py`, feature `randomizer` in
tools/overlay_patch.py.

**What a check is in the game.** Every gadget and weapon the game ever
gives goes through GiveItem (func_L00_002618D8), from character dialogues,
pickups and the Gadgetron vendor alike (VendorBuyDialogUpdate,
func_L00_0029CDE0); every infobot ends in UnlockPlanet (func_L00_00261848),
whether a flying infobot (InfobotUpdate, func_L00_002D7298, class 750) or a
character's (Novalis's plumber, Batalia's deserter and commando, Oltanis's
scrap merchant, Quartu's scientist, ...), often followed by ShowPlanetBanner
(func_L00_00263DB0), and a giver may show a banner of its own right after
its GiveItem (Al: "You got the Heli-Pack upgrade!", Helga: "You've
purchased a Swingshot!"), which with the check redirected named the wrong
item (the owner's fifth round): every queue_dialogue_message call in a function that
holds a GiveItem or UnlockPlanet call is hooked too, and shows the
Randomizer's banner for the check collected this frame instead (banner_due,
cleared at each frame start); a Gold Bolt sets its spot's flag
`D_0014BFC0[level][k]` and saves (GoldBoltUpdate, func_L01_00309078, class
1134); the Zoomerator, the Raritanium, the Codebot and the Nanotech
upgrades set bytes 0, 1, 2, 4 and 5 of the global flags `D_0013D490`
(Panda291's PS3 randomizer treats them the same way, as items 0x30-0x35).
The item retail gives names the check: every item is given at exactly one
check (`src/randomizer.c`'s table, which the host tests check), an infobot
by the planet it unlocks (Eudora's henchman unlocks Blarg Station, the
exploding ship there Rilgar, the bouncer Umbris: the game's own calls), a
Gold Bolt by its level and flag. Each Gold Bolt moby carries its flag as
the s32 at its pvars+0 (GoldBoltUpdate's `vars->id`); the table's `spot`
column pairs each of Panda291's spots with that flag, from the level data's
positions, so each spot has its own rule.

**Where the code is.** src/randomizer_play.c holds the checks, the
collected view and the autosaves; src/randomizer_text.c the banners and
the prompts' redaction; src/randomizer_vendor.c the vendor's list and its
mystery entries; src/randomizer_hud.c the 7-orb health display;
src/randomizer_play.h what they share. The per-level stubs, src/rz_hooks.s,
are written by tools/gen_rz_hooks.py. (Entries below dated before
2026-10-24's tidy name src/randomizer_play.c for all of it.)

**The hooks.** tools/gen_randomizer.py scans each level's code for every
`jal` of GiveItem, UnlockPlanet, ShowPlanetBanner and the gold bolt count
(count_gold_bolts, func_002160E0, which GetUnspentGoldBolts
sums for the Gold Weapons' vendor), every memcard_Save call (the givers'
autosaves, among them GoldBoltUpdate's, and the ship's at a planet change),
and the moby update loop's call of a moby's update
(MobyUpdateLoop, func_00213C78 + 0x58, `jalr $3`), the vendor's three
VendorBuildItemList (func_L00_0029B770) calls, and the DoGifPaging call
that ends Pause_DrawSaveSlots (the pause menu's badges, see rz2); feature
`randomizer` sends them to the level's stubs in src/rz_hooks.s (one per
level and hook, passing the level), 1113 words over the 19 levels. The GiveItem hook maps
the item to its check and gives the check's item instead (a vendor entry is
also marked bought in the vendor's stock list `D_0015EED0`, bit 0x40, as
GiveItem would, so it leaves the list); the UnlockPlanet hook does the same
for a planet other than the level itself and Novalis, and the planet banner
that retail shows right after is skipped; the save hook finds the Gold Bolt
spot whose flag is set and whose check is not collected, and takes the
collected view off around the save ("The autosaves" below); the count hook
returns the record's count.

**The collected view.** The givers decide what to offer from what the
player owns: Helga sells the Swingshot while it is not owned, an infobot
deletes itself once its planet is unlocked, the Trespasser pickup once the
Trespasser is owned, the Pilot's Helmet's too (class 1290), the Nanotech
vendor sells the second upgrade once the first's flag is set. With the
rewards shuffled, "owned" is the wrong question: a Swingshot received
elsewhere would make Helga keep hers, and her check with it, forever; a
planet unlocked by another check would delete the infobot that was a check
of its own. So while a giver's moby updates, four arrays show whether the
giver's check has been collected instead: the inventory `D_0013D5C8` for
the items retail gives, the "has had" bytes `D_0013D5F0` beside it
(GiveItem sets an item's; the Magneboots, Bolt Grabber and Hoverboard
pickups, Skid, the Grindboots scientist and the RYNO salesman test those
rather than the inventory, which is why the Magneboots came back after a
reload in the owner's play of 2026-10-24), `D_0013DE48` for the planets
infobots unlock, `D_0013D490`'s five bytes for the special items; the real
arrays come back
when the update returns, with any other byte the giver changed kept, and a
grant inside the update puts the real arrays back for its duration. The
givers' classes come from the same scan: the UpdateMoby roles
(config/overlays/names.tsv) of the functions the GiveItem and UnlockPlanet
calls sit in, plus the infobot, the Nanotech vendor, the Trespasser and Hydrodisplacer pickups (Moby1005Update)
and class 188, whose helper gives an item (gen_rz.c, per level), and
Pokitaru's resort owner (class 114, from 2026-12-22), whose helper gives
the O2 Mask after the jet. Before then he ran without the view: once the
real O2 Mask was owned from another check, any load of Pokitaru after his
hangar talk deleted him, as retail does once the mask is had, and the jet's
check was never given. Also from 2026-12-22: Hoven's miner (class 282,
miner_update), who gives the Raritanium by setting its flag himself, and
Pokitaru's trader (class 298), who sets the Persuader's byte in
item_available himself rather than call GiveItem; both show their own
banner right after, so both are FLAG_BANNER_FUNCTIONS too. Before then both
gave their retail item whatever their check held, with retail's banner
(its name hidden: "You got ???"), and a run whose logic needed the miner's
check could not be finished. The Raritanium pickup (Moby37Update, class 37)
that was thought to be Hoven's giver is placed in no level, and is no
longer listed, nor a stand-in host (PICKUPS). Kalebo III's taxis (class
1410, from 2026-12-23) are listed too: hidden until the Map-o-Matic is
owned, they waited for the real byte, so with the Help Desk lady's check
after the grind rail holding another item no taxi came; under the view
they come once that check is collected, whatever it gave. An item's byte
that turns 1 under the view is its check collected, as a special item's
flag is (view_restore). A moby's
class is its `oclass`, the halfword at +0xA6 (include/moby.h; the edition's
other code reads it there too). The builds up to 2026-10-24 read +0xBC,
the command byte and its padding, so no giver was ever recognised and the
view never applied: the Magneboots pickup came back after a reload and
Helga sold her check again after a death with the Swingshot still unowned
(the owner's fifth round), both givers deciding by the real inventory;
checked on a live moby over PINE (Ratchet's class 0 at +0xA6, 0x100 at
+0xBC) and fixed. The view also needs `active` set before the givers'
first updates: the frame hook that reads the record runs at the first
gameplay frame, after the arrival, while the givers decide at their first
update during it, so after a Load Game from the card (the title screen
leaving `active` clear) every giver saw the real inventory and stayed: NPCs
and the Magneboots came back on a reload but not after a death (the
seventh round). The record is read at the level's init as well. Consumers
(the Swingshot's targets, the Trespasser's locks, the galactic map, the
HelpDesk, the hero) update outside those mobys and see the truth. A special
item's giver writes its flag under the view: a byte that turned 1 is the
check collected, and the Nanotech vendor's change of the health maximum is
undone (the player keeps the maximum the received upgrades give). The
Gadgetron vendor is not under the view (its menu runs as a game mode, not
a moby update): its list is rewritten instead, below. The
health maximum is 4, one more with the Premium Nanotech received, three
more with the Ultra: 5, 7 or 8, as Panda291's randomizer has it, where
retail only sells the Ultra after the Premium and so only knows 5 and 8.

**The vendor's list.** Retail's vendor (VendorBuildItemList,
func_L00_0029B770, called on opening and after each purchase) lists its
stock, `D_0015EED0`: the level's weapon as a purchase, every weapon bought
before (bit 0x40, set by GiveItem) as an ammo entry, then ammo for every
other weapon owned. A purchase is the weapon itself, so owning it and
having bought it are one thing, and the buy dialog treats an entry by its
kind: an ammo entry sells ammo at the weapon's ammo price, a purchase entry
gives the item. With the rewards shuffled the two come apart. The first
build marked the vendor's weapon bought in the stock list when its check
was collected, so the entry turned into an ammo entry for a weapon the
player did not own, with its empty counter flashed on the HUD as retail
does after a weapon purchase (the owner's third round); and a reload
rebuilds the stock from the level (VendorStockLevelInit), which would show
the purchase again. So every VendorBuildItemList call is hooked (three per
level: VendorOpenMenu's and the dialog's two) and the Randomizer rewrites
the list retail built: a purchase entry stays only while its check is not
collected (it is the check, whether or not the weapon came from another
check); an ammo entry stays only for a weapon really owned; and a weapon
owned from elsewhere whose purchase is still listed gets the ammo entry
retail skipped for it (the level's item info table, ammo price at +8 of
0x18, and item sound table give the entry; LEVEL_DATA `vendor_items`,
`vendor_sounds`, from the builder's own lui/addiu pairs). The cursor is
kept on an entry. The Bomb Glove, a start item the first vendor gives, is
always owned, so the list is never empty.

**Seven health orbs.** HudHealthDraw (func_L00_0023A1A0) lays the orbs
out by their count: 8 and 5 have tables (two rows of four; three over
two), anything else is the row of four, so the 7 of the Ultra Nanotech
without the Premium drew seven orbs over four places (the owner's fifth
round). Hud_RegisterHealthBank (func_L00_00235790) loads the drawer's
address with a lui/addiu pair, which feature `randomizer` points at the
edition's drawer (ee_rz_health_draw_c, src/randomizer_play.c): for a count
of 7 it draws four over three, the three centred under the four as retail
centres the two under the three, with the backing bars of a row of four
(48) and of three (32), porting retail's drawing with its constants
(the element's fade over 8, bars 32 tall 16 above the orbs, rows 32 apart,
the orb icon 0x7536 and its 30 phases, the bar icon 0x7580); any other
count is retail's. Seen in PCSX2 with the maximum forced to 7: four over
three, the filled orbs bright.

**Helga's taxi.** Kerwan's Helga (QuestGiverUpdate, func_L03_002DBC38,
class 890) sells the Swingshot on a platform the Swingshot leaves; a rail
lift, the taxi between her platform and the course's first island
(RailLiftUpdate, func_L03_002DE088, class 0x3F4), is linked to her. Her
talk sets its autostart (pvars + 0x8C), so it drives to her during the
first meeting; her offer's scene (dialogue entry 2, game mode 2) and the
purchase clear its started flag (+ 0x7C) and give it its trigger volume
for the Swingshot's exit; on a later visit, once the Swingshot is owned
and she deletes herself, she starts it outright. A stopped lift whose
started flag is clear hides, or, with autostart or the hero in its volume,
goes back to its far end and drives over again. With her check giving
something else the player would be stranded (the owner's request,
2026-10-24), so the moby update wrapper reads her link and the taxi's
started flag before her update (which deletes her) and, while the
Swingshot is not owned, gives a taxi that had started its flag back, or
starts one that never started outright when her update collected the
Swingshot's check. Before the flag was kept, only the outright start was
there: a taxi still on its way when the offer was bought (the first
meeting skipped early) arrived, went back to its far end and drove over a
second time (the owner's report, 2026-11-13; reproduced in PCSX2), and a
parked one vanished during the purchase and came again from the far end.

**The Grindboots scientist's west door.** Blarg Station's scientist
(fred_update, func_L06_003024C8, class 1105) is linked to two
door rings (moby_rotation_group_update, class 1021): the grind rail's
(pvars + 0x160) and the west door to the shuttle's stop beside him
(+ 0x164). Turned down, he opens the west door, and with Ratchet in his
room the shuttle comes to that stop for the ride back to the docking bay
("Return to docking bay"). His purchase shuts and locks the west door
(set_moby_and_links_to_states_8_and_9: closing, then shut with command 1,
which its own trigger does not open) and opens the rail's; he waits in his
state 5 until Ratchet grinds, then opens the west door and goes. With his
check giving something else and the Grindboots not owned, the room had no
way out (reproduced in PCSX2: rail door open, west door shut and locked,
the scientist in state 5). So after his update, while he is in his states
3-5 and the Grindboots are not owned, the west door, once shut, opens as
his refusal opens it (set_moby_and_links_to_states_4_and_5,
func_L06_002F6790).

**The vendor's item display.** The cursor on an entry shows the item's
model: Vendor_InitItemDisplay loads the item record's class through
LoadMobyClassResources, which looks the class up in the level's gadget
directory and reads it in. The Charge Boots' class (2000, R&C2's model) is
spliced into every level's core and not in that directory, and the loader
run off the end of it froze the game when the cursor reached the entry
(the owner's fifth round). The call is hooked (one per level) and skipped
for that class: the model is already in memory. The three per-item display
tables have 37 entries, so record 36 is read within bounds.

**The vendor's weapon demo.** On leaving the vendor after buying a weapon,
the game plays the demo of the weapon bought: the hero's pose with it,
which equips it (VendorStartWeaponDemo, func_L00_0029C070, sets the hero's
pending item and loads the weapon's class). The vendor remembers the
purchase in its record (`D_L00_001CA7C0` + 0x48 in level 0; -1 none), right
after its GiveItem call. With the reward shuffled, that demo equipped the
vendor's own weapon, unowned and without ammo, over whatever the check had
given (the owner's second round). The list hook's call that follows the
note clears it unless the reward is the vendor's own item, so the demo
plays only for an item that landed in its original place; otherwise the
vendor closes as it does for an item without a demo and the hero keeps
what the check gave. The record's address per level is tools/modseg.py's
LEVEL_DATA entry `vendor_state`, from VendorBuyDialogUpdate's own
lui/addiu.

**A seed with the Charge Boots in a build without them (2026-11-07).** A
seed made in a build with the boots keeps them in its record (`with_boots`),
so a save of it loaded in a build without Going Commando still has the boots'
check and the bonus vendor check. The boots' check pays a Bolt Cache there
(2,500 bolts, the bonus entry's price; text 0x5426) and still sets the two
cheat bytes the boots are (gCheats[8] and its "seen" byte, both saved), so
when the save is loaded in a build with the boots again they are owned; the
check is collected, so the bolts are not paid twice. The bonus vendor entry
is item 36, which in that build is retail's record, a Devastator copy: its
class (157) is in every level's gadget directory, the panel shows the
chicken as for every purchase, and its name is redacted as retail's item 36
name. A seed made without the boots has neither check, in any build.

**The Charge Boots in the pool (rz4, rz5; 2026-10-24).** A build with
the Charge Boots (EE_HAS(EE_FEATURE_CHARGE_BOOTS), src/features.c) has the
95-check pool: the Charge Boots are an item, received as
the cheat toggle switched on, and the bonus vendor check is the vendor of
the seed's planet (the record's `bonus_planet`) selling the edition's item
36 for 2,500 bolts (the owner's price; the record's `bonus_price` byte is
kept at 0, "2,500", for its format). The list hook appends the entry while
the check is not collected and writes the price, the Persuader's price and
no ammo into the level's item info record 36 first. The first build listed
it on the seed's planet only; retail keeps a weapon on sale everywhere once
a vendor has offered it, so the record remembers (flag bit 1,
`RZ_FLAG_BONUS_SEEN`) and every vendor lists the entry from then on (the
owner's sixth round); the trigger is landing on the seed's planet, as a
planet's own weapon goes on sale everywhere from the visit on, not opening
its vendor (the seventh), and the Persuader halves the price to 1,250; the vendor shows the
item by its own record (the boots' class and icon, from tools/gen_items.py).
Buying it is the bonus check (rz_check_for_vanilla(RZ_CHARGE_BOOTS) is
RZ_CHECKS_BASE, which has no table row: its words are "You got the ...!")
and never a weapon demo. The entry still shows the Charge Boots, not the
item the seed put there: the mystery icons (rz4) are not built.

**The O2 Mask early.** Retail plays Orxon as Clank until the O2 Mask (the
mask comes from Pokitaru, whose infobot is in Orxon's Clank section), and
that section's gates open for Clank and his Gadgebots only; Blarg Station's
drawbridge is lowered from the Clank side too. With the mask shuffled early
the player arrives as Ratchet and both would stay shut, so Panda291's
randomizer forces them on PS3 when the mask is owned
(Lawrence/mods/randomizer/LocationSyncing.lua, FixPlanetsForPlayer): on
Orxon the level triggers 1 and 4 done and the gates' and the infobot's save
bits set (bytes 30, 35, 102 and 103 of the level's 256, `D_0014C290`), and
the gadgebot door (uid 83), the main gate (673) and the two minor gates
(812, 813) deleted; on Blarg Station the level trigger 1 done
(`D_0014C150`, 16 bytes a level), which spawns the drawbridge lowered
(DrawbridgeUpdate's first state). The edition does the same, once per
visit, at the level's first moby update (the earliest hook, before any
gate's own first update reads the tables), through the moby update list
and DeleteMoby (src/randomizer_play.c, o2_early_fixes). One of Panda291's
writes names a planet 87 and is left out. A visit begins at
InitLevelResidentState (func_L00_0023D9C0, hooked in the level's init),
which a Load Game of a save on the same level runs too: the first build
counted a visit per level change only, so a reload on Orxon brought the
gates back (the owner's sixth round). Worked in the owner's play as
Ratchet on Orxon before the reload.

**The autosaves (the owner's tenth round, 2026-10-24).** A load from the
title screen brought the save back "as a normal game": the original items
owned, the shuffled ones gone, Helga and the Magneboots offering their
original item again; a load from the pause menu's Load page had seemed
fine. Two causes, both in the game's autosave (memcard_Save, func_0020BFC8),
which the givers call right after giving (Helga's QuestGiverUpdate, the
pickups' SpinningPickupUpdate, GoldBoltUpdate, the Nanotech vendor) and the
ship at every planet change (ShipTravelTo). (1) It serialises the
inventory, the "has had" bytes, the planets and the flags the moment it is
called (memcard_PrepData into the card buffers), and inside a giver's
update those arrays hold the collected view: the card got the vanilla items
as owned and the real ones as not, which the title screen's load restored
as the truth (the pause menu's Load keeps the hero's state in part, which
hid it). Every memcard_Save call in a level's code is now hooked
(ee_rz_save_c, replacing the GoldBoltUpdate-only hook) and the view comes
off around the call. (2) The autosave writes the game's records and the
current level's page only, never the record's page 19, so a save that
only ever autosaved since its last full save came back with the record as
the full save left it: the checks collected since uncollected, the Gold
Bolts not retained (the owner's fourth round). The record is now written
by the Randomizer itself (ee_rz_record_autosave, src/randomizer_save.c):
every change to the record marks it dirty, and the gameplay frame hook
then starts the game's own save sequence for page 19 the way memcard_Save
does for the current level's page, writing the machine's page index
(D_0013D390 + 0xD0), packing the game's records and page 19 into the two
card buffers (D_0014EFD0, D_001507D0), and setting the request (+0xE4 =
0xF) with the card (+0xE8), under memcard_Save's own conditions: a card
with the save's file, an autosave before (the mask at +0xFC), no sequence
running (+0xDC < 3) and no request waiting (+0xE4 < 0). A giver's own
autosave is queued first in the same frame, so the record follows it a few
frames later. Only a level's gameplay frames run the hook, never the title
screen's, nor a cutscene's: a quit during the cutscene right after a check
(a planet arrival, say) loses the record's change while the game's own
autosave of the item stands, a narrow window left open for now. Checked in
PCSX2 in two halves: the ship's autosave at a planet change ran through the
hook (a Gold Bolt flag set over PINE had its check collected by it), and
the record's page, written with the dirty flag poked over PINE, came back
intact from a title-screen load (its new check collected, the card's
sequence ending without error); the whole flow in one run awaits the
owner's play. The Orxon Magneboots the owner still saw come back after a
title-screen load are this: the card's "has had" byte for them was the
view's.

**The load-time pass (the owner's twelfth round, 2026-10-24).** With
reloads fixed, the givers still came back on a revisit of their planet
(Helga, the Orxon Magneboots). A level's load runs every moby's update once
in MobyLoadTimeUpdatePass (func_L00_002657B8, + 0xC8, `jalr $3`), before
the update loop's first run, and a giver decides to stay or go at that
first update: the Magneboots pickup tests the "has had" byte in its state 0
there, without the collected view. Measured over PINE: on arriving at
Orxon the pickup was in state 1 while the hook had not been called once on
the level. The pass's call goes to the same per-level stub as the loop's.
Checked in PCSX2 both ways: with the Magneboots check (index 52) collected
the pickup removes itself on arrival (state 253); with it uncollected it
stays (state 1).

**The vendor display, third round.** The mystery tile now fills its 32x32
frame edge to edge, as the item icons do (it was 2 pixels short a side,
smaller than its neighbours on the strip). The panel's chicken stood where
the item's own offset puts that item's model (Vendor_InitItemDisplay: the
panel's base point plus a per-item offset, 0x30 an item at `D_001C8C20`,
LEVEL_DATA vendor_pose, plus its price-line lift once, twice with the
Persuader's prices), off-centre for a chicken; the hook now takes that
offset back out, turned into the world by the vendor camera's matrix
(transform_vector_by_basis). The owner found the result good but a little low: the
chicken now comes down 0.15 rather than 0.35. The hologram in the beam is
re-posed every frame by VendorMenuUpdate (func_L00_0029D988), which copies
the item's tilt (x, y) from its table and the spin (z), then calls the
placement function; that one call (the one whose delay slot passes the
hologram, `addiu $a0, $a0, 0x300`, one per level) is hooked
(ee_rz_vendor_holo_c) and the chicken's tilt set to 0, so it stands upright
and keeps spinning; the pose is rewritten each frame, so nothing piles up.
Upright, some chickens still stood off the beam's axis (the owner): the
hologram also gets two per-item offsets each frame, tuned to the original
weapon (FastVecAdd of a table entry): its place in the beam (`D_001C9C50`,
the addition before the placement whose delay slot indexes the table) and
the pivot its spin swings around (`D_001C9C30`, turned by the hologram's
matrix, the first addition after it). Both additions are hooked
(ee_rz_vendor_holo_add_c, two a level) and skipped for a purchase entry.
The mystery tile's background is now the weapon icons' own, measured on
their frames: a diagonal gradient from (129, 135, 242) at the top left to
(64, 68, 164) at the bottom right, without the rim (the owner: it should
look like its neighbours).

**The PS2 vendor-exit freeze (2026-10-25).** On a PS2 (an HW-BC PS3; never
in PCSX2) leaving any vendor in a Randomizer save froze the game, in every
seed, with or without a purchase. Bisected with builds that switched hooks
off: every display hook off, fine; the list rewrite off, froze; the chicken
hooks off, fine; the hologram pose hooks off, froze; the panel chicken
alone, fine; the hologram chicken alone, fine; both chickens, froze; the
panel chicken with the hologram as the stand model, froze; both chickens
with the stand's slot holding the weapon at 2%, fine. So the game freezes
when no model of the vendor's weapon class is drawn during the visit: the
vendor loads that class into the gadget buffer on opening
(LoadMobyClassResources in Vendor_InitItemDisplay, which the edition lets
through) and Ratchet's own weapon class back on leaving (VendorMenuUpdate's
exit, 8 frames after the Triangle press), and drawing a model of the loaded
class does bookkeeping that the reload relies on; which bookkeeping exactly
was not found. The display's third slot, the stand under the panel's
model (already hidden since the chicken stands on the panel's floor), now
holds the entry's weapon, drawn as a speck, so the class is drawn every
frame. Not the cause: the mod segment's size (relinked 8 KB lower, still
froze), the code cleanup (the build before it froze), the autosave hooks
(leaving a vendor saves nothing), the chicken's shadow and collision flags.
Confirmed fixed on the owner's PS3.

**Gold Bolts.** All 40 are ordinary Gold Bolt mobies (class 1134) in the
level data, Batalia's included, and each spot has its own rule since
bb1e2e8; the class 0x305 suspected here gives no Gold Bolt. World
pickups keep the model of the item retail put there, by decision: the
banner on picking one up names the item received.

## rz4: the vendors' mystery entries and the givers' prompts (2026-10-24) — built; awaiting the owner's test

**What it does.** In a Randomizer save a vendor's purchase entry is a check,
not the item it is named after, so it shows as a mystery (the owner's
design): in the icon strip a blue tile with a question mark, in the item
panel the name "???", on the display stand the Morph-o-Ray's chicken
instead of the item's model, at the entry's own price (the Blaster's slot
costs the Blaster's 2,500 bolts whatever it gives). Ammo entries, which are
the weapons owned, stay as they are. The chicken on the panel's stand is
posed upright facing the camera (the item tables tilt a weapon for the box,
which showed the chicken from above), at 0.6 of its size and a little
lower, through the display's placement call after the pose is set; the
stand's slot holds the entry's weapon at 2% of its size, a speck (see "The
PS2 vendor-exit freeze" below; the first build scaled a stand chicken to 0,
and the Novalis vendor froze on opening with it, so a scale of 0 is not
safe for the drawing; the slogan's empty string is safe, the game pads it
and moves on to an advert); the hologram keeps its pose. The
selected item's slogan on the scrolling line ("BLASTER! POINT IT MORE OR
LESS AT THE BAD GUYS...", msg_string in VendorMenuUpdate, four calls) is
blank for a purchase entry, so the line moves on to the vendor's own
adverts; the Charge Boots entry's slogan was a stray text id of record 36
(the owner's report). A character offering a check (Helga's
Swingshot, Al's Heli-Pack, the Nanotech vendor's upgrades, the races'
prizes) names the item retail has there in its prompts; the Randomizer
redacts that name to "???" while the check is not collected. The banner on
receiving names the real item, as before.

**How.** The icon strip (VendorDrawIconStrip, func_00239A00, in every level
program) asks GetIconFrame for frame 0 of a purchase entry's icon and frame
2 of an ammo entry's; its four calls are hooked, and a frame 0 of an item's
icon (0xEA60 + item) becomes the tile's (EE_ICON_MYSTERY 0xE9A1, drawn by
tools/gen_hud.py with 4x4 supersampling as one 32x32 frame under a palette
page of its own; src/hud_icons.c appends the icon, frame, image and palette
pages). The item panel (VendorDrawItemPanel, func_00239CF8) names the
selected entry through msg_string: its three calls are hooked and answer
"???" (text/strings.tsv 0x5420) for a purchase entry, but for the ammo
entry's own line (0x4F5D). The item display (Vendor_InitItemDisplay) builds
the item's model and its stand with InitMobyInstance: both calls are hooked
and get class 270, the chicken, for a purchase entry (every level has the
class). The prompts: msg_string's entry is the edition's already (feature
edition_text, src/text_hook.s); the hook now lets retail's lookup return to
it first and hands the string, the id and the program to ee_rz_redact_c
(src/randomizer_play.c), which, in a Randomizer save outside the pause menu
and for retail's own ids, replaces the name of every uncollected check's
item on the current planet with "???" (an infobot check's "Infobot"; the
game's names from the text table, tools/gen_randomizer.py). Retail's banner
is the exception for a check holding its own item (2026-12-22): the
banner's queue (queue_dialogue_message, queue_formatted_dialogue_message)
copies the text the moment it is queued, and a giver can queue "You got the
Persuader!" before its check counts as collected, which kept "???" on
screen; called from there, such a check's name is left, as the banner is
the item being received. A check holding its own infobot showed no banner
at all where its giver shows none of its own after UnlockPlanet
(Batalia's deserter with the Gaspar infobot) until 2026-12-23: the
redirected unlock turns retail's banner for that planet off, and the
infobot's own unlock then raised exactly that banner. The Randomizer's
banner for an infobot it is giving now comes first (ee_rz_planet_banner_c);
Novalis's plumber, whose own banner follows, still shows one. While the
vendor's menu is up it replaces instead the names of every uncollected
vendor check's item, since a vendor sells the stock of every planet visited
(the Charge Boots by the edition's name), and only while the cursor is on a
purchase entry: an ammo entry is for a weapon owned and names it, where
every weapon's but the Bomb Glove's read "???" before 2026-10-29. The result lives in one of four buffers while the
caller draws it. Side effect, accepted: a HelpDesk line on that planet
naming the item reads "???" too. The vendor's menu being up is a flag the
list hook sets and the gameplay frame clears (no gameplay frame runs while
the vendor is open). Not yet tried in play.
## The effect pool and the stack: freezes at big explosions (2026-10-25) — fixed; awaiting the owner's test on the console

**Symptom.** Two freezes with the same shape: Rilgar's first Extermitank
on a first visit (PS3, a moment after the explosion begins; not seen in
PCSX2 on a save past that point) and the Nebula G34 warship's break-up at
the end of Blarg Station, which PCSX2 reports as an R5900 exception, "Jump
to unaligned address" at a PC like 0x4F006FFF, 0x4F007FFF or 0x4F008FFF, in
a normal save, with 16:9 on or off, with the enemies killed or not, and
with every level-code hook put back to retail's words in memory (the EE
interpreter: PCSX2's recompiler ignores writes to code it has compiled).
Flying away from the warship had worked on an earlier build.

**Cause.** The game keeps its effect records (sparks, debris, glows: 64
bytes each, the type byte indexing D_001CE100's update table, run by
func_00218A80 every frame) in a pool that a bitmap allots
(func_L00_00268760 searches 0x800 slots over D_L00_001B1C00). The level's
bump allocator (func_L00_002422D8, from a pointer the loaded level
provides) hands the pool out last, and it runs up toward the stack at the
top of RAM: on retail's layout 0x800 records end 48 KB below 0x2000000.
The Charge Boots class in every level's core (tools/splice_boots.py) moves
everything after the core up by the core's growth (level 6: 0xF500), so a
pool that fills past about 1,770 records writes over the stack. The
warship's break-up reached 1,817 within one frame (count 0x719 at
gp-0x6B0C, base 0x1FE34C0 at gp-0x6B14, the pool's end past 0x1FFFB40
with the stack pointer at 0x1FFFBA0): the callees' saved registers came
back as particle floats, a load through s2 = 0x4800000B faulted
(BadVAddr 0x48000026, EPC in func_L00_0026BB18, one type's update) and the
caller's s5 = 0x4F006FFF became the jump the recompiler reports. Read from
a PCSX2 savestate of the hang: its "PCSX2 Internal Structures.dat" holds
the EE registers (zstd members; the CP0 block is found by the EE's PRId
0x2E20), eeMemory.bin the RAM, so the kernel's saved context, the faulting
function and the stack walk came from the file, not the debugger. The
same state, resumed after the allocator's three constants were lowered in
memory, ran through the whole explosion.

**Fix (tools/overlay_patch.py effect_pool).** func_L00_00268760's three
constants (addi $1, $24, -0x800; addi $6, $0, 0x800; addi $10, $24,
-0x800) become 0x400 in every level: the pool keeps 51 KB of headroom
below the top of RAM, as retail's 48 KB. A burst of more than 1,024 live
effects loses its latest sparks; the normal count on Blarg Station before
the break-up was 118 live, 502 high water. The alternative, 62 KB less in
every core, has no obvious source: the class blob is 46 KB and its texture
16 KB. The level-data growth is the kind of change to check for again:
anything that enlarges a level's resident data moves this pool.

**The Pyrocitor's cut-out (2026-11-21).** The Pyrocitor's flame is effect
records too (type 0xC, spawn_spinning_and_fading_effect_particle), and its
damage is collected from them (update_pyrocitor_flame_effect_slots): with
the pool full, create_part2 returns 0, no flame is made and nothing is hit
while the button is held. Measured on Novalis (Challenge Mode save): the
level keeps about 600 records alive by itself, and holding fire took the
count to about 1,000 within two seconds, against a limit of 1,024. Most
levels have room for a full retail pool, so the limit is now each level's
own (src/effect_pool.c): once the level has placed its pool, the three
constants in its program become the most records that end STACK_ROOM
(32 KB) below the top of RAM, up to retail's 0x800, never below the 0x400
on the disc. The 32 KB is the game's own top-of-RAM layout: its startup
code (crt0, func_0012D868) gives the main thread a fixed 16 KB stack at
0x1FFC000 and a 16 KB heap below it. Measured in PCSX2 from savestates, the
stack's deepest use was 16,284 bytes, at boot; Pyrocitor fire, combat, the
pause menu, a card save and the Batalia and Blarg Station loads stayed above
it, and the heap stayed all zeros. The unused heap is the margin. The
level's allocator (func_L00_002422D8) reserves the full 0x20000 bytes for
the pool either way, so the records only use RAM the pool always held. The
instructions are written once per level load, with the data cache written
back and the instruction cache cleared after. On Novalis the limit became
0x800, with about 500 KB left to the top of RAM, and the Pyrocitor fired
through a full hold. The Randomizer's gadget models go above the pool's
end, so at the level's load the pool first leaves out the room the
level's stand-ins need (ee_rz_model_room), where that keeps it at 0x400
or more. Where the pool starts depends on the save's progress: the level
loader leaves out the placed mobys of finished missions and of enemies
killed for good, and everything after them moves down. Blarg Station on a
first visit places 719 mobys and its pool starts at 0x1FE4AC0, 79 KB
below the 32 KB reserve: 1,232 records at most, and with 0x400 records
13.6 KB above them, less than any model (the smallest 24 KB), so its
stand-ins show the chicken. A finished Blarg Station places 541 and its
pool starts at 0x1FC3540, with 215 KB to the reserve: every model fits,
and the pool takes the rest.

## rz: the Randomizer's Starting Planet (2026-10-25) — confirmed working

**What it does.** The Randomizer page gets a third row, Options, under
Reuse Seed. It opens Randomizer Options, a page with one row, Starting
Planet, which Cross steps through Novalis, Veldin and Random. Novalis is the
default. Veldin is retail's start: the tutorial, then the flight to Novalis.
Novalis skips the tutorial and lands on Novalis with 750 bolts. Random lands
on a planet the seed picks among Novalis, Aridia, Kerwan, Blarg, Batalia and
Orxon, also with 750 bolts. A Randomizer New Game takes the setting; a
Reuse Seed code carries its own.

**The logic.** A start other than Novalis takes that planet's infobot out
of the pool and puts Novalis's in, so checks and items still pair up; the
start's items are the planet's infobot and the Bomb Glove. Random's planets
are those with at least two checks open from the start alone: Eudora,
Rilgar, Umbris, Gemlik, Oltanis, Quartu, Kalebo III, the Fleet and Veldin
open none, Gaspar and Hoven one. The planet comes from its own state of the
seed's generator, so it stays the same across re-rolled fills. Novalis and
Veldin give the same layout. `RzLayout` and the record keep the start mode
and the logic's start planet (the record's former padding).

**The seed code.** The first eight presses carry
(seed * 3 + start mode) * 64 + weapon mode * 16 + logic version in base 11:
1,116,452 seeds. The logic version is 3, so version 2 codes are refused;
saves made under version 2 keep playing as made. A code overrides the
Randomizer Options page: Reuse Seed starts as the code says, and a Random
code lands on the same planet for everyone. Eight presses of base 11 hold
214,358,881 values and this uses all of them, so a further option chosen
at seed time needs fewer seeds per value or a tenth press.

**Starting past the tutorial.** After the new-game reset
(RestoreGameFromStream, func_00209DC0, which ee_fe_reset_c wraps) the
record goes into page 19 and the game state gets the start planet as its
level (D_0015EE84), that planet unlocked the way UnlockPlanet
(func_L00_00261848) does it without its banner (its byte in D_0013DE48 and
the next entry of the galactic map's list D_0013D618), and gBolts
(D_0015EE98) = 750. GameBootSequence hands D_0015EE84 to the level load,
as Load Game's saves do; the opening movies play only for a first load of
level 0, and the Veldin-to-Novalis movies only when leaving level 0, so
neither plays. The disc's initial state already owns the Bomb Glove (10
bombs, on the quick select), as a retail new game does. The new save on the
card holds all of it (memcard_MakeWholeSave runs after the reset). Against
an early retail save on Novalis the game records differ only in bolts,
statistics and options.

**The page.** A copy of the Video Options page: its title box with
"Randomizer Options", a copy of its toggle list (ToggleList_PadInput,
func_00221E60: Cross flips the row's byte, the row shows its first text
while the byte is nonzero) over one row, and its prompt box. The row's byte
stays 1 and its first text is the setting's name, so a flip is a step to
the next value (ee_rz_options_update). With three rows the Randomizer
page's list box is the Options page's own, so the Video page's retail
sequences take the boxes there and back.

**Where the setting lives.** Bits 1-2 of the flags in the edition's record
on the card (the main file's last 16 bytes, beside the Drek bit), so it
holds across power-offs for every save. Leaving the page writes a changed
setting once, in the background: one libmc command per frame in the card
machine's idle turns, as the card scan reads (four blocking commands at
once held the pages still for about a second). Without a card or a save
directory it stays for the session. The card scan reads it with the
record.

**Verified in PCSX2** on copies of a test card: the Randomizer page shows
three rows; Cross steps the row through Veldin, Random and back to Novalis;
Random stays on the card (flags 4) and the next power-on's New Game used it;
New Games landed on Novalis (Random's pick for one seed) and on Kerwan
(another), each with 750 bolts, the planet alone on the galactic map's
list, Ratchet with Clank and the Bomb Glove. A Veldin start goes to level
0 with 0 bolts and no planet unlocked. The Reuse Seed code of seed 12345
with Random landed on Aridia with 750 bolts, as the host tests predict.
Not yet run on real hardware.

## rz: seed codes tell only Random from the other starts (2026-10-26) — working

**What changed.** Novalis and Veldin starts give the same layout, so a seed
code no longer tells them apart: its first eight presses carry
(seed * 2 + random start) * 64 + weapon mode * 16 + logic version, the
random-start bit 1 for Random. Reuse Seed with a code of the other kind
starts in the tutorial or on Novalis as the player's own Starting Planet
says (Novalis when it is Random); a Random code lands on the planet its seed
picks, the same for everyone. The Randomizer Options page is unchanged.
1,674,678 seeds per code, up from 1,116,452; the logic version is 4, so
version 3 codes are refused, and saves keep playing as made (the record
holds the start mode and planet). `rz_code_encode`/`rz_code_decode` take and
give the random-start bit rather than a start mode.

## rz: Start skips cutscenes in a Randomizer save (2026-10-26) — working

**What it does.** In a Randomizer save, Start alone ends an in-level
cutscene or a movie, as in Challenge Mode; elsewhere retail still wants all
four shoulder buttons held with it.

**How.** The in-level cutscene update (CutsceneModeUpdate,
func_L00_0029A300) and the movie player (read_mpeg, func_0023B740) end on
Start alone when the Challenge Mode flag D_0015EFA0 is set, the completion
count D_0015EF20 is above 0, a level is loading (D_0015EFD8) or no level is
loaded; each tests the count once, with lui $2, 0x16; lw $2, -0x10E0($2).
tools/overlay_patch.py (feature cutscene_skip) points that pair in every
level program at ee_cutscene_skip (src/randomizer_play.c), which read_record
sets to the count's test or a Randomizer save as each level loads, before
its cutscenes, and whenever the record is read again. Raising the count or
the flag instead would bring Challenge Mode's other perks: the doubled
bolts (func_L00_00261B00), the cheat codes (Cheats_PollCodes) and its
prices. The feature stops the build if either function holds other than
one such load in a level.

**Verified in PCSX2** on a new Randomizer save: Start during the Novalis
arrival cutscene returned to play (control mode 24 to 0) within half a
second; with the word cleared over PINE, Start alone left the cutscene
running.

## rz: infobots at Gold Bolt spots and world pickups (2026-10-26) — working on the console; not yet played on the five spliced levels

**What it does.** In a Randomizer save, a Gold Bolt spot or a world pickup
whose check holds an infobot shows a turning infobot instead of the bolt or
the item. Its touch takes the check at once, without Ratchet's hold-up, the
camera's cut or the pickup's cutscene; the infobot banner follows and the
game saves.

**Gold Bolt spots.** GoldBoltUpdate (func_L01_00309078, class 1134) keeps
the spot's id at pvars+0, and takes a touch quietly, without the hold-up
(hero state 0x72) and the camera cut, when pvars+0xC is nonzero, as retail
does for some spots. The moby update hook (ee_rz_moby_update_c) sets that
word for a spot whose check holds an infobot.

**World pickups.** The Trespasser (class 1005), Suck Cannon (1120),
Hydrodisplacer (1016), Pilot's Helmet (1290), Magneboots (18), Raritanium
(37), Morph-o-Ray (1354), Bolt Grabber (1388) and Codebot (1428) each start
a cutscene on touch. Before such a pickup's update runs, the hook makes the
pickup's own test (the hero within its update's radius plus 0.5 and 2.5
units of height, the pickup in its idle state 1), and for an infobot check
collects the check, marks the pickup's mission trigger done as its touch
would (SetLevelTriggerDone, func_L00_002512D8), autosaves and deletes the
pickup. The Map-o-Matic is not among them: an NPC gives it.

**The stand-in.** CreateMoby (func_0020D348) makes a moby of class 750, the
infobot, for the spot or pickup, with its host's update and draw distances.
The host's update carries it every frame: its position, and its yaw turned
by 0.02 and kept within -π..π, the range the game's angle functions expect
(a yaw past it breaks the moby's matrix, and it draws nowhere or as stray
polygons over the pause menu). The stand-in's own update never runs, and
the host draws at scale 0 only while its stand-in exists. The game can
clear a moby it made once the hero is far off, then give the slot to
another class, and it compacts its moby array, so a stored pointer goes
stale on its own: each stand-in names its host as its spawner (moby+0xB8)
and is checked before every write. One that is gone is forgotten, never
written, and made again at the host's next update; without one, the host
keeps its own model.

**The class in every level.** Aridia's, Gaspar's, Pokitaru's, Kalebo III's
and Veldin's data lack class 750. tools/extra_classes.py (a stage of
tools/patch_levels.py, which tools/install.py runs) copies Novalis's blob (0x15140 bytes) and its two textures' pixels
(0x5000 bytes) into each of those cores where the moby classes end, as
tools/splice_boots.py does for the Charge Boots: the class table grows in
place, the texture and GS RAM upload tables get the new entries, the
palettes go into GS RAM, the sound block gets a span per class, and an
archive that outgrows its retail sectors moves to the end of the image
(none does: every patched archive fits in its retail sectors). The tables
are read again after the core's offsets shift, since the boots' texture and
the gadget blobs lie past the insertion. The cores grow by 0x1A200 bytes,
which moves the heap and its last block, the effect pool, that much nearer
the stack; those levels keep at least 0x40000 bytes below it. Loading the
class at run time instead, into a third part of the gadget buffer, took
that room from the HUD arena (0x64000 bytes, of which the menu icons' bank
needs 0x4FD00 decompressed), and the icons decompressed over address 0.

Tested in PCSX2 on Kerwan, Aridia and Gaspar: the pause menu and quick
select stay clean beside a stand-in, and leaving a spot and coming back
keeps one stand-in per host. Played on the console on levels with their own
infobot class only.

## rz4: the Drone Device's vendor entry froze the game on leaving (2026-10-26) — fixed; confirmed on PS3

**Cause.** Vendor_InitItemDisplay (func_L00_0029C9E8) loads the entry's
weapon class into the gadget buffer and shows it, except for the Drone
Device (item 24): it loads nothing and shows class 0x1DF, the drone itself,
which the level keeps resident. A mystery entry's stand slot holds the
panel's class as a speck (see "The PS2 vendor-exit freeze" above), so for
the Drone Device it held the drone. The display animates its panel and
hologram models once, stops them (anim_speed 0) and clears their
collision, but leaves the stand as it is, which suits a still model. The
drone there kept its animation and its collision, and leaving the vendor
after selecting the entry froze the game on a PS3 (never in PCSX2).

**Fix.** The Drone Device's stand slot keeps retail's own class (1447), at
the speck's size. The vendor loaded no class for the entry, so no model of
a loaded class needs drawing.

## rz: Orxon as Ratchet, the Nanotech banner and the save pages after a card swap (2026-10-26) — fixed; confirmed on PS3

**Orxon with the O2 Mask early.** Two faults remained after the early-O2
fixes (see "The O2 Mask early" above). The Clank section's lab doors
(class 1015, HeightGlideUpdate, func_L10_002DA468) start in state 0, reach
state 2 (shut) at their first update and open when a gadgebot lock (class
1302, func_L06_00309170) or a pressure button (class 1031,
func_L10_002DA678) moves them to state 3 (rising; 4 open). Both count as
done once their level trigger (1) is: a button every frame, a lock once,
at its second update, for the doors in state 2 by then. The door behind
lock 66 (uid 1) is too far from the landing site to have had its first
update when its lock fires, so it stayed shut for good, and the Magneboots
and Pokitaru's infobot behind it were out of Ratchet's reach. With the mask
early, every lab door in state 2 now goes to state 3 before its update
(open_lab_door). Second, the deletions walked the moby update list, which a
moby joins at its first update: the gadgebot door (uid 83) and Clank, who
stands at the landing site for the visit retail plays as Clank (class 87,
uid 9), were never deleted. The search now covers every moby the level
placed (the table from `D_00160058` to `D_0016005C`, where the spawned ones
begin), and Clank is deleted too. So is the gate into the room of
Pokitaru's infobot (class 353, uid 800): in retail the last gadgebot lock
(uid 261, ten gadgebots) mans a turret (class 1346, LinkedTurretUpdate)
that shoots the Blarg ships and a wall, then opens that gate; the ships and
the wall stay, and Ratchet leaves the room another way. Tested in PCSX2 (the O2 Mask given in RAM
on a save that had not seen Orxon's Clank section): Clank and the gadgebot
door gone, the infobot room's gate gone, all eight lab doors open as Ratchet reaches
them.

**The Nanotech vendor's banner.** NanotechVendorUpdate (func_L10_002E9718)
sets the upgrade's flag at the purchase, which gives the check's item and
its banner, then on a later update autosaves and shows "Premium Nanotech
acquired" (0x271C, or 0x271D) through queue_dialogue_message, which replaced the
item's banner. That call is now hooked (tools/gen_randomizer.py,
FLAG_BANNER_FUNCTIONS) and shows the Randomizer's banner for the check
bought. Tested in PCSX2: a Premium Nanotech check holding Gaspar's infobot
shows "Infobot for Planet Gaspar acquired" after the vendor's autosave.

**The save pages after a card swap.** The title screen's New Game and Load
Game pages kept the green R badges and seed lines of the card read at PRESS
START. Their slot list's draw now reads the card again once the machine's
summary of the slots differs from the last read, as the pause pages'
already did. The pause pages' name box was stretched for the seed line once
a Randomizer save was known and never returned to retail's height, and a
Load Game of a save on the same planet (fresh class data, the stretch gone)
left it short because the copy still counted as installed. And after a
save over a slot the box came back short: the overwrite question plays its
own sequence on the name panel (SEQ_CONFIRM_NAME, 0x84, as on the title
screen), from the name box out to the question's box and back, and the
panel rests at its end rather than replaying the page's. The box now
follows the last card read both ways, with that sequence stretched at the
name box's end as the title's is, and a copy the class table no longer
points at is made again (pause_name_fit). The title screen's name box keeps the
height the start menu gave it until the next PRESS START. The pause Save
page shows the
badges and the stretched box with a Randomizer save on the card, and
keeps the stretched box with the whole seed after a save over a Randomizer
slot, the question's box at retail's size.

**The card swap, second round.** On the PS3 a swapped card still showed
the first card's green Rs, over its EMPTY slots too. A scan records the
card's summary of the slots when it starts; one that stopped before
reading the card (libmc refusing a command, or the title loop's check for
a card the machine has yet to accept) published nothing, and its summary
then stood for a card it never read, so the card never counted as changed
again. Such a scan now forgets its summary (scan_abort), the title's
rescan waits for the machine to have checked the card twice (card_ok), as
the background scan does, and a badge is drawn only on a slot the page
shows a save in. Confirmed on PS3: Rando, Drek Defeat and back.

## Vendor ammo: the dialog opens at the most ammo the player can buy (2026-10-26) — working

Choosing an ammo entry at a Gadgetron vendor opens the buy dialog at the
largest quantity the player can buy, rather than at 1: the smaller of the
units the bolts pay for and the units the weapon has room for. Left lowers
it as in retail. A full weapon, or one the bolts cannot pay a unit of,
keeps 1, which the dialog refuses as retail does.

The dialog is VendorBuyDialogUpdate (func_L00_0029CDE0; NTSC decomp
FUN_L00_0029ba78). Its opening state sets the quantity to 1
(D_L00_00161F30 in level 0, level-local; LEVEL_DATA `vendor_quantity`
from that lui/sw pair) and decides whether left and right may change it;
its draw (func_L00_0029FD68) shows the quantity and the total, and the
purchase buys that many. The opening state's one call of func_L00_00251E30
(the display's placement of the dialog's moby, + 0xF4,
EE_SITE_VENDOR_AMMO) comes after the quantity is set and before anything
reads it; overlay_patch.py's `vendor_ammo` feature sends it to
ee_vendor_ammo_open (src/vendor_ammo.c), which makes the call and sets the
quantity to the same upper bound retail's right press stops at: bolts over
the ammo price (item info +0x8, or +0xA when the vendor record's +0x40 is
set) and the item's maximum (+0xE) less the ammo held (0x13D530, an s32
per item). Nothing is saved, so saves stay retail's.

## Hoven's force fields block Ratchet until their tri-pads are done (2026-10-26) — fixed; confirmed working

Hoven has three force fields (class 1345), each in front of a set of three
tri-pads (timed activation pads, class 886): on the floor for two of them,
on a wall for the third. In retail Ratchet walks straight through a field
before its pads are done. Now a field stops him, from either side, until
its pads are done; then it lets him through as before. It does no damage:
the field's code never hurt Ratchet.

**What was wrong.** The field's update (func_L12_00309590, OpenRAC's
update_moby_draw_and_monitor_linked_state) watches one pad of its set
(pvars word 0, a moby index). While that pad's group is not done (state
!= 7) the field stays in state 1 and draws its five electric bars from a
draw callback (draw_hoven_jittered_quad_layers, func_L12_00309730: bars at
heights 1 to 5 of the field's own frame, each from y -3 to 3 in the plane
x = 0). Once the group reaches state 7 it clears its collision (moby +
0x94) and goes to state 2. So the field was meant to block until then, but
its class's collision data never could: the box's eight vertices all sit
at z = +32767, which leaves a flat square, and at the class's scale
(1/4800) that square is 1.3 cm across. Moby collision vertices are 16-bit
in world units of scale / 1024 (the collision kernels multiply the moby's
rows by its scale, + 0x2C, against a position x 1024), so no vertex
values reach a 6 x 5 unit wall at that scale.

**Fix.** In state 1 the field calls IsBSphereVisibleScaled(m, 48.0)
(func_L01_00276680) every frame; overlay_patch.py's `hoven_fields`
feature sends that call (func_L12_00309590 + 0x94) to
ee_hoven_field_visible (src/hoven_fields.c), which makes the same call
and, on a field's first one, rebuilds its collision:

- the class's collision box (shared by the three fields) gets new vertex
  values around the bars, keeping its face list and face types: x
  +-0.25, y +-3, z -0.5 to 5.5;
- the field's scale becomes 0.25 (4096 vertex units a world unit), and
  its local bounding sphere (+ 0xF0) covers the box, which
  refresh_moby_spatial_bounds (func_0020ED48) turns into the world sphere
  and the moby grid cells the collision queries look in;
- the field gets mode bit 0x01 (+ 0x34), with which MobyProc does not draw
  a moby. The class's own mesh is a 1 cm placeholder quad, invisible in
  retail, that MobyProc draws at the moby's scale; at 0.25 it became a
  flickering grey slab about 12 units across. The bars come from the
  draw callback, which uses the field's position and rows only.

The hero's body query (flags 0x324) skips only faces of type 3, so the
box's types (0xE9, 0xFF) block him. Nothing is saved: each load of Hoven
reads the disc's data and the hook builds the wall again.

**Tested in PCSX2** on a real save (a fresh Challenge Mode run, flown to
Hoven; Ratchet placed in front of a field with RAM writes, then moved
with the stick): he stops 0.7 units short of a field's plane (his
capsule's radius plus the wall's half thickness) from either side and
stays there; no grey slab. Standing on the three floor pads of the second
field's set took the group to state 7; the field cleared its collision
and Ratchet walked through. The wall-mounted pads of the first field
(struck, hero state 0x11) were not tested.

## rz: the hoverboard races, Skid's agent, the RYNO salesman, the vendor's ammo names, the Pilot's Helmet and moved stand-ins (2026-10-29) â€” fixed; awaiting the owner's test

**The collected view covers the planet's own checks.** A giver's reward is
always a check of its own planet; what else it tests is a prerequisite.
The view replaced every check's byte, so a prerequisite read as "that
other check collected" rather than "owned". Skid's agent on Aridia
(class 786) starts his trade from his dialog table (process_menu_entry,
func_00217AE8: entry kind 2 tests an item owned, kind 3 an item owned
and not had, kind 4 a special item's flag); his entry 1 tests
`D_0013D490[0]`, the Zoomerator, which under the view meant "the Rilgar
race's check collected", so with the Zoomerator from anywhere else, or
from the race itself (below), he never traded. The Gadgetron CEO on
Kalebo III (class 1455, func_L16_002E7C70) tests the Hoverboard's
inventory byte, which meant "Skid's check collected". The view now
replaces only the bytes whose check is on the planet being played
(`in_view`); every other byte keeps the truth, and keeps what the giver
does to it. The trade's entry does not take the Zoomerator (its flags
lack bit 8, with which Npc_TryStartDialog clears a kind-4 entry's flag).

**The Rilgar race.** The race's host (UpdateMoby_918, func_L05_00317F80)
sets the Zoomerator's flag itself at a win, then shows "You won a
Platinum Zoomerator!" (0x1395) and, for a skill point, 0x53DB, then
autosaves; it called no GiveItem, so it was never a giver: the win gave
the real Zoomerator, the check stayed uncollected, and the banner read
"You won a Platinum ???!" (its name redacted, as the check's). The class
is a giver now (tools/gen_randomizer.py GIVER_FUNCTIONS): under the view
its flag test at the race's start reads the check, and the flag it sets
at a win is the check collected. Its queue_dialogue_message calls are hooked
(FLAG_BANNER_FUNCTIONS): a banner shown while a special item's byte has
turned 1 under the view collects that check on the spot, with the
Randomizer's "You won a ...!" for the seed's item. A save whose race was
won before this keeps the real Zoomerator and the race's check open: the
next win collects it.

**The race's finish** (2026-12-23). The host hears of a win from hero code,
not from a moby update: the hero's race progress
(update_hero_hoverboard_race_progress, func_L05_00254DE8, in Rilgar's and
Kalebo III's programs) sends the host command 1 at the third lap only for
first place while the prize's byte is 0, the Zoomerator's flag on Rilgar
and the Hologuise's inventory byte on Kalebo III. With that item owned from
another check a first place counted as a loss: no check, and the mission
"Win the hoverboard race" stayed open. Its one call
in each of the two programs now goes through ee_rz_race_progress
(src/rz_hooks.s), which runs it under the view, where the byte is the
race's check collected.

**The RYNO salesman** (Rilgar, class 925) is a character, not a
Gadgetron vendor entry: the check's kind is RZ_KIND_GADGET, so his lines
read "Buy ??? for 150,000 bolts" until it is collected (vendor checks
are redacted only while the vendor's menu is up). Eleven vendor checks
remain; the logic and the seed codes are unchanged.

**The vendor's ammo names.** While the vendor's menu is up only the
vendor checks' names are redacted, and only while the cursor is on a
purchase entry: an ammo entry names the weapon owned. Every weapon's
ammo but the Bomb Glove's (no check) read "??? Ammo".

**The Pilot's Helmet pickup** (Moby1290Update, func_L00_002E1850) puts
the helmet on Ratchet itself after its GiveItem (`D_00141510 = 7`, the
head slot GiveItem fills for a type-2 item): with the check giving
something else, Ratchet wore a helmet he did not own. After a giver's
update, a head slot holding the Pilot's Helmet without the helmet owned
goes back to what the update's grant left there.

**Stand-ins follow a moved host.** On Eudora, with Ratchet some 80 units
from the Suck Cannon pickup (class 1120), the game moves the level's
mobys down a slot (the pickup to the next lower address, the Eudora
lieutenant into its old one). The stand-in named the old address as its
host, so it was forgotten, left to run the infobot's own update, and a
new one was made; with no free moby at that moment (CreateMoby keeps a
freed slot for two frames) the pickup got its own model back, showing
the Suck Cannon where the seed had an infobot. A stand-in now carries
STAND_IN_MARK at its pvars + 0: a marked infobot never runs its update,
and one whose host moved is found by the old address and follows. A host
waiting for its stand-in stays drawn at scale 0.

**An infobot for a planet already open.** UnlockPlanet
(func_L00_00261848) returns at once for a planet already unlocked and
shows no banner for the current level, so such a grant passed unseen;
the Randomizer's banner is shown for it.

**Tested in PCSX2** (the test save, the record changed over PINE):
Eudora's pickup with an infobot from 134 units down to 8: one marked
stand-in throughout, the pickup at scale 0 before and after the move at
about 80 units. Skid's agent with the Zoomerator's flag set and the
race's check open: his dialog took entry 2 (kind 4, the Zoomerator) and
traded, the Sonic Summoner check collected, the Zoomerator kept; with
the flag clear, entry 1 and no trade in 120 s. Gaspar's helmet pickup
giving the PDA: the check collected, the head slot 0, Ratchet in his
own cap with the PDA. Not tried: a race won (Rilgar or Kalebo III), the
RYNO salesman's lines, the vendor's ammo names, the Kalebo CEO's offer.

## rz: a check in the world shows its item (2026-10-29) â€” first part built; tested in PCSX2

**What it does.** A Gold Bolt spot, a world pickup or a world infobot whose
check holds another item than its own shows that item's model in its place,
and its touch takes the check at once (no item has a cutscene that plays on
any planet). An infobot holds still, as InfobotUpdate keeps one at rest;
anything else turns about its upright axis at a quarter turn a second, the
rate of the game's own pickups. A Gold Bolt at a pickup or an infobot is a
live bolt, with its turn, its bob and the hold-up of every Gold Bolt; a
weapon plays the vendor's demo of it.
Code: `src/randomizer_world.c`, which took over the infobot stand-ins of
2026-10-26 (src/randomizer_play.c keeps the checks and the collected view).

**The hosts.** Gold Bolt spots (class 1134), the world pickups (the
Trespasser, Suck Cannon, Hydrodisplacer, Pilot's Helmet, Magneboots,
Raritanium, Morph-o-Ray, Bolt Grabber and Codebot) and the world infobots
(class 750, InfobotUpdate) whose check is one of their planet's own (the
Kerwan train's, Orxon's two, ...). A host whose check holds its own item
plays as retail. Otherwise its stand-in, a moby of the item's class made by
CreateMoby, takes the host's place every frame, so it follows a host that
moves: the Kerwan infobot rides the train in its state 5 and then flies its
paths. A spot takes its touch quietly (pvars + 0xC); a pickup's touch is
taken before its update starts its cutscene; an infobot is taken as it turns
to its message (state 8), deleted, with its check's banner and an autosave.

**The models.** A stand-in's class must be in the level's memory. Every
level has the infobot, the Gold Bolt, and the gadgets Ratchet wears, each
the class of its item record (+0x10 of the 0x4C-byte records): the Sonic
Summoner (433), the O2 Mask (1289), the Pilot's Helmet (1290), the
Magneboots (173), the Grindboots (195), the Map-o-Matic (614), the Bolt
Grabber (618), the Persuader (407), the drone of the Drone Device (479) and
the Charge Boots (2000). The packs are drawn on a Clank (601), as the Gadgets
page shows them: the Heli-Pack's top rotor and hand rotors (607, deployed by
its sequence 6, as the Gadgets page plays it), the Thruster-Pack's thrusters
(608) and the Hydro-Pack's pods (609). The Map-o-Matic, the Bolt Grabber and
the Persuader are drawn three and four times their size. Clank, the packs and
those gadgets are attachments of Ratchet's: CreateMoby gives their mobys
flags the visibility list skips (+0x34 bit 2) and, for some, no animation
(bit 0x40), so they were drawn nowhere; a stand-in clears both, and plays its
sequence 1 as the Gadgets page does, without which the pieces skinned to the
class's joints are shrunk (the Hydro-Pack's back pod). The weapons and the gadgets Ratchet holds live compressed in each
level's gadget directory, unpacked into one of two 0x18000-byte decode
buffers only while held or shown by the vendor (LoadMobyClassResources,
func_00205270, which maps their materials onto textures the level keeps
resident); the Hoverboard, the Zoomerator, the Nanotech cans, the Codebot, the
Raritanium exist on one planet only, and are copied into the other levels'
data (below). A model a level has no room for is the Morph-o-Ray's chicken
(class 270, in every level).

**The weapons and the gadgets Ratchet holds.** A stand-in unpacks its own
copy of the class. The gadget directory is the core index's {count, offset}
at +0x80, entries {core offset, class id, compressed size, 0}; the 21
classes unpack to 0x5D50-0x16340 bytes (tools/gen_randomizer.py measures
them from the disc). The copy goes into the free RAM above the effect pool:
the pool is the last of the level's allocations, and the edition's holds as
many records of 0x40 bytes as end 32 KB below the top of RAM, up to 0x800
(src/effect_pool.c), so from the pool's end to 32 KB below the top nothing
is used (several hundred KB on most levels; on Blarg Station, nothing a
model fits in on a first visit; see the Pyrocitor's cut-out). The pool's start is a word every level program reads from $gp in
create_part2 (func_L00_00268760), 0x1601EC or 0x16022C. LoadMobyClassResources
itself unpacks it, with its decode buffers' base (the fifth entry of the
level's buffer table) pointed there for the call and its cache of the entry
last unpacked and its buffer put back after, so it also maps the materials
onto the level's resident textures and fills the class's runtime table. The
class's slot is pointed at the copy every frame the stand-in is carried (the
vendor showing that weapon points it at its own buffer). Six models a visit
at most; one with no room is the chicken. A weapon's origin is its grip, so
these stand-ins, and the Persuader, are placed by their bounding sphere's
centre (+0x00, floats in 1/1024 units), a frame late as they turn.

**The one-planet items.** tools/extra_classes.py copies each class, with its
textures' pixels and palettes, from its own planet's data into every level
lacking it, as it copies the infobot: the Hoverboard (84, Aridia's cutscene),
the Zoomerator (1002, Rilgar), the Nanotech can (645, Orxon's vendor), the
Codebot (1428, Quartu), the Raritanium (37, Hoven). Together some 139 KB of
core, which moves the effect pool, and the free RAM above it, that much
nearer the stack. Free RAM above pool record 0x400, measured in PCSX2 with
the infobot's copy already in: Rilgar 77 KB, Blarg Station 82 KB, Quartu
135 KB, Veldin 301 KB, Gemlik 350 KB, the rest 538 KB to 4.2 MB. Rilgar,
Blarg and Quartu get none of the items (SKIP), so the gadget models keep
their room there. A level's class table holds 222 classes at most: the
engine has 224 slots (moby_class_resources), and the level's loader
registers two more classes after the table's (the shared overlay's
0x0023FA00, for the level's content variant). With 223, Batalia's and
Umbris's loads hung on the loading screen (2026-10-31; 222 loaded). Umbris
(218 with the boots) gets all but the Codebot, Batalia (220) the can and the
Hoverboard, Gemlik (221) the can; the order is EXTRA's, the infobot first.
The can is drawn at 2.5 times its size.

**Standing upright.** A model is drawn as its class lies, and most weapons lie
on their side. The vendor's hologram stands each item it sells by a pose
table (D_L00_001C9C30 in level 0, 0x30 an item id: rot.x and rot.y at +0x10,
rot.z spinning; LEVEL_DATA vendor_holo_pose, from VendorMenuUpdate,
func_L00_0029D988), and a stand-in of an item it sells takes the same turn.
Items it does not sell have no pose there (the Suck Cannon and the
Morph-o-Ray, found in the world, read 0), and a model can carry its own turn
instead: those two, the Metal Detector, the Trespasser, the Hologuise and the
PDA the quarter turn about y the vendor gives most weapons (-pi/2; +pi/2
stood the two weapons upside down), the Nanotech can a quarter about y. An
item with an entry in the table stands by it whether the vendor sells it or
not (the Hydrodisplacer's is -pi/2); the Swingshot's is none, and it stands
as its class lies. The chicken shown for a
model with no room keeps its own stance, and has a Gold Bolt's glow
(initialize_gold_bolt_data at its making, update_gold_bolt_glow_rings each
frame; the hosts' own glow shines round the other stand-ins, and the
chicken's own update never runs). Those two are in every level but Veldin's
tutorial, which has no checks (tools/modseg.py NOT_IN_TUTORIAL). A weapon's class plays its draw (sequence 0, the
weapon unfolding) when made; the vendor lets it finish, then blends to
sequence 1 (VendorMenuUpdate's d_blend(hologram, 1, 0, 8)). A stand-in of an
item the vendor sells starts in sequence 1, so it never unfolds as Ratchet
comes near (caught mid-draw, the gloves looked tiny). So does every model of
the gadget directory, as the Gadgets page shows them: the draw carries the
equip sound, and the Metal Detector at Aridia's island played it over and
over, heard before the stand-in was in sight.

**The bounding sphere of a new moby.** A stand-in Gold Bolt has its sphere
set when it is made (refresh_moby_spatial_bounds), or the visibility list
never takes it and its update never runs. The call went through LVL() under
the executable's name, func_0020ED48, which the overlay catalogue does not
list: tools/modseg.py gave such a name 0 for every level (meant for the title
screen's functions), and the call jumped to address 0. On Orxon that ran on
to an R5900 jump to 0x44800000 as play began (a seed with a Gold Bolt at its
infobot and its Magneboots pickup); on Gaspar it happened to come back, the
sphere never set. A level's copy goes by its func_L00_ name
(func_L00_00251E30), and modseg.py now stops at a name the catalogue lacks
unless it is one of the title screen's (TITLE_ONLY).

**Clank and a Gold Bolt.** GoldBoltUpdate takes no touch from Clank (hero
modes 0 and 3 only); retail puts no Gold Bolt where he goes, but a stand-in
can be one: Orxon's Magneboots pickup, in its Clank section. Clank's touch
(GoldBoltUpdate's reach: 3 units, 2 in height) takes a stand-in bolt at once,
as a pickup holding another item is taken, without Ratchet's hold-up.

**A weapon's demo.** A weapon the vendor sells, found in the world, plays the
demo the vendor plays when it is bought. On leaving, VendorMenuUpdate runs its
exit (state 2, 40 frames); for an item with a demo scene
(`vendor_item_cutscene_index`, D_L00_001CA320 in level 0; -1 none, the RYNO
among them) start_vendor_exit_cutscene (func_L00_0029C070) places the scene
in front of the vendor moby, puts the weapon in Ratchet's hand and streams
the scene, state 3 plays it, and close_vendor_menu puts Ratchet in front of
the vendor and returns to play. It plays only for a vendor the menu was
opened on (its mode word +0x40 is 0; the remote vendor the game opens with
no moby never plays one). So the find, once taken, opens the menu
(open_vendor_menu, func_L00_0029BA20) on a vendor moby of its own (class 11,
in every level) made at the find, facing Ratchet and drawn at scale 0, and
puts the menu straight into its exit with the weapon noted (+0x48); the
moby is deleted at the first gameplay frame after. The table's entries past
the vendor's items (ids 28 on) read 0, the Bomb Glove's scene, so only the
weapons, the Taunter and the Drone Device play one. Every level with checks
has a vendor. The other items, the hand-held gadgets among them, are taken
at once.

The find goes from play straight into the scene. Opening the menu is the
shop's entrance: open_vendor_menu plays the vendor's greeting (Moby_PlaySound
3 on the vendor moby), fades out (FadeToBlack(4), whose four frames are drawn
and shown before it returns) and leaves the screen black (gFadeLvl 1); the
exit then waits its 40 frames in that black, and load_scene_chunks_with_fade
(func_L00_00245E98) fades out once more after reading the scene. For a find,
those calls go through `ee_rz_vendor_sound_c` and `ee_rz_vendor_fade_c`
(src/randomizer_world.c; call sites from tools/gen_randomizer.py), which
skip them while the menu is open on the find's vendor moby; gFadeLvl
(`LEVEL_DATA` `fade_level`) goes back to 0 and the exit starts at its last
frame. The last frame of play holds while the scene streams from the disc,
and the scene cuts in with its own sounds and music.

**The galactic map** runs the level's moby updates too. With the stand-ins
kept there, leaving Oltanis crashed the game on the map every time (an R5900
jump to an address made of text), and the same flight without them did not;
the stand-ins are kept in play and in-level cutscenes only, and on the map a
stand-in only keeps its own update from running.

**The live bolt.** GoldBoltUpdate keeps its flag at pvars + 0 and takes a
spot's byte in `D_0014BFC0`. The stand-in bolt borrows spot 3's: the byte is
cleared for its update and given its value back after, and the touch's
autosave credits the host's check instead (rz_world_before_save, called by
the save hook before it reads the spots). The moby update loop
(MobyUpdateLoop) runs only the mobys of the visibility list
(build_resident_visibility_list, func_0020E6B8), which takes a moby within
its update distance (+0x30, 0xFF for always). The bolt keeps its host's
distance until Ratchet's hold-up starts, and 0xFF from then on: with the
host's, its updates stopped mid hold-up, the animation unfinished and
Ratchet held in it; with 0xFF from the start, its first update ran on the
galactic map, and the game crashed there. It runs only in play (game mode 0).
A pickup holding a Gold Bolt does not update: hidden, its own touch test
never runs.

**Bookkeeping.** A stand-in carries a mark at pvars + 0x7C (past every field
GoldBoltUpdate uses; InfobotUpdate never runs on one) and names its host as
its spawner (+0xB8). A spot, a pickup or an infobot keeps its stand-in under
its own identity (its flag, the level's one pickup, its planet), and a
stand-in whose host the game moved to another slot is found by the old
address and follows it.

**Where a stand-in stands.** At its host's model's middle, not the host's
origin: a pickup's origin can be on the floor under its model. Aridia's
Trespasser pickup (class 1005) stands on its platform with its middle 1.84
units up (its bounding sphere: centre 63.04 over an origin at 61.2, radius
1.7), and the Magneboots there stood on the floor, tiny. The lift is read
from the host's own sphere (refresh_moby_spatial_bounds at its own scale)
before the host is first drawn at scale 0, and kept with the stand-in. The
boots are Ratchet's own: the Magneboots and the Grindboots 0.27 units across
(bounding sphere radius), drawn at twice their size about their middle, and
the Charge Boots 0.24, drawn at 2.25 times. That puts all three at about 0.55,
between the Taunter (0.48) and the Pyrocitor (0.67), measured at the Aridia
spot; at 3 times (0.8) the boots outsized every weapon.

**A dormant infobot.** InfobotUpdate's first state hides an infobot whose
pvars + 0 is 0 (+0x34 bits 0x41, state 1) until the level wakes it. Blarg
Station has two Rilgar infobots: one locked in the warship's room, one at
the warship's shuttle that wakes once Ratchet is back from the
self-destruct. Both are the planet's check, under the same key, and a stand-in
Gold Bolt went to the dormant one at the shuttle, takeable before the
warship. A dormant infobot shows no stand-in and hands back one it carried.

**Tested in PCSX2** (the test save, the record changed over PINE): at
Gaspar's helmet pickup, every resident model in turn through
`ee_debug_rz_model` (a class every stand-in takes instead of its item's), the
pickup hidden; a Gold Bolt there: the hold-up played, the helmet's check
collected, the Gold Bolt count 3 to 4, spot 3's byte back to 0, the pickup
gone; Kerwan's train infobot holding the O2 Mask: the mask rode with it,
and its touch (the infobot set to rest) took the check without a cutscene,
Ratchet then wearing the mask. Not yet then: the weapons' and the
one-planet items' own models, the vendor's weapon demo for a weapon found in
the world, a scale per model (all done since). Then the weapons' models (the Blaster,
Pyrocitor, RYNO, Swingshot, Trespasser and Hologuise unpacked at that
pickup), and the demos: the Blaster at the helmet pickup and the Pyrocitor at
Gaspar's Gold Bolt spot 0 played the vendor's demo at the find, Ratchet then
in play with the weapon in hand, Gaspar's own vendor untouched.

The one-planet items at that pickup: the Hoverboard, Zoomerator, Raritanium,
Codebot and both Nanotech cans drawn with their own textures, no exception in
the log.

Orxon (the seed of the freeze, its save as Clank before the O2 Mask): both
stand-in bolts set up and turning, no exception; Clank at the Magneboots
pickup's bolt took it (check 53 collected, Gold Bolts 0 to 1, the pickup and
its bolt gone). At the helmet pickup: the Blaster, Pyrocitor, RYNO, Mine
Glove, Walloper and Tesla Claw as the vendor stands them, the Morph-o-Ray
turned, the Nanotech can upright, the chicken (a seventh weapon) upright.

Round of 2026-10-30 (seed R2 Square L2 R2 R1 Left R2 R2 Right, seed 1616784):
retail's infobot banner ("Infobot for Planet Aridia acquired", shown when a
check gives its own infobot, here the Plumber's) is never redacted; the word
"Infobot" is an infobot check's name, and Novalis's other infobot check was
still open. Orxon's Clank-section infobot (check 51) needs the Devastator,
the Visibomb or the RYNO in the logic: Ratchet, who plays Orxon once he has
the O2 Mask, meets two gunships on the way, which Clank's way does not
(logic version 5).

Round of 2026-10-31 (the same seed's layout on the test save, PCSX2):
Umbris, Batalia and Gemlik, at 222 classes, load and play; the Magneboots at
Aridia's Trespasser pickup stand on its platform at 3 times their size;
Blarg Station's stand-in Gold Bolt is with the warship room's infobot, the
shuttle's dormant one showing nothing. A vendor freeze on Blarg Station and
Metropolis, gone once the RYNO was found, did not reproduce (the layout, the
items owned, the Taunter or the Metal Detector in hand, the Charge Boots
entry listed, the RYNO's model unpacked at its Metropolis spot).

## rz: the game froze loading a planet after a visit with a weapon stand-in (2026-11-06) — fixed; awaiting a console test

In a Randomizer save, a flight could freeze on the planet view from space
before the next planet showed (Rilgar to Hoven, Kerwan to Umbris). Both
departure planets had a stand-in showing a model from the gadget directory
(Kerwan: the Mine Glove at the Eudora infobot, the Swingshot at a Gold Bolt
spot; Rilgar: the Decoy Glove, the Devastator). Such a model is unpacked
into the free RAM above the effect pool (src/randomizer_world.c, the gadget
directory's models). The galactic map and the flight are game mode 6, in
which the old level's program keeps running, its mobys included; within two
seconds of the map opening, the next planet's load writes over that free
RAM, while the stand-in moby and its class's slot still point at the copy.
The copies were forgotten only at the new planet's first moby update.

On the first frame of mode 6 (from the pad hook, the one edition hook that
runs on the map and through the flight; the mode-0 frame hook does not),
the stand-ins showing a copy are deleted, the classes' slots get back
retail's pointers (kept when the copy was made) and the copies are
forgotten (`rz_world_any_frame`). Back in play without a flight, the hosts
make their stand-ins again and unpack anew.

**Measured in PCSX2** (the harness save with seed L1 L2 R2 Circle R2 Square
Right Square L2's layout): on Kerwan the Swingshot's model (class 190) sat
at 0x1FAE700-0x1FB6840, its stand-in alive through the map and the flight;
the copy's RAM changed 2 s into mode 6, with the old level still current.
PCSX2 flew on without freezing in four flights; whether a flight freezes
depends on what the load writes there and when.

## rz: a weapon's demo turns until its camera sees Ratchet (2026-11-06) — built; awaiting test

A weapon found in the world plays the vendor's demo of it
(`start_weapon_demo`). `start_vendor_exit_cutscene` stages the scene at the
vendor moby's place plus `vendor_exit_cutscene_local_offset` (4 units ahead)
turned by the moby's turn, with Ratchet facing back toward the moby, and the
scene's camera moves in front of him, looking back at him. The edition made
its vendor moby at the find, turned toward Ratchet, but Ratchet stands on
the find when he takes it, so that turn came out as 0 every time: the demo
played 4 units off in a fixed world direction, and at Eudora's Gold Bolt spot
the scene and its camera ran into the cliff.

The demo is staged where Ratchet takes the item, turned toward the most room
around him (`stage_facing`). The lines start from the floor under the find
(`floor_below`, a line 10 units down): a find floats over its floor (Eudora's
Gold Bolt by the ship 2.7 units over the slope), and the scene plays on the
ground. One `coll_line` (func_L00_001EFFF0) in each of 16 directions, 22.5
degrees apart, at the demo camera's middle height (1.6 units up) measures how
far the level lets it go, up to 12 units; the point hit is in coll_line's
result record (`LEVEL_DATA` `coll_hit`, + 0x20). The stage faces the middle of
the widest run of neighbouring directions open to 12 units; where none is (a
pit, a narrow ledge), the widest run open to 4.6 units, the camera's own
reach; of runs as wide, the one nearest the play camera's side. The pick is
then tested along the camera's path with `coll_line` from his chest to eight
points that bound it with a wide margin (measured from `player_camera +
0x140` through the Blaster's, the Devastator's and the Glove of Doom's demos:
x 0.2..3.8 ahead of him, y -1.2..1.2, z 0.2..2.4; the other weapons' are not
measured). If that path is blocked, the 4.6-unit pick is tried the same way,
and failing both the direction that reaches farthest is taken. coll_line
cannot see what has no collision, such as a tree's leaves: at Eudora's Gold
Bolt by the ship a facing whose path tested clear put the camera in them.
Preferring open ground turns the camera away from such places.
`ee_debug_rz_reach` holds the last demo's 16 reaches, from the play camera's
side turning left, and the rule that picked the facing (2 open ground, 1 the
camera's room, 0 the farthest reach). Tested in PCSX2 at Eudora's Gold Bolt by
the ship (the Glove of Doom, approached from the landing pad): the camera
stands on the open side, clear of the tree. An approach from the tree's side
and the PS3 are untested. The vendor moby is placed so the
game's own staging lands on the find (the offset is read through the
`addiu $a1, $gp, offset` at + 0x80 of each level's start_vendor_exit_cutscene).
Once play resumes, `set_race_camera` (func_L00_00217718, camera reset)
puts Ratchet back where he took the weapon, facing as he did, as Kerwan's
taxis put him at a stop.

## rz: a Randomizer game starts with the HelpDesk off (2026-11-06) — built; awaiting test

A Randomizer new game turns the HelpDesk's voice and text off
(`gHelpDeskVoice` 0x15EF1C, `gHelpDeskText` 0x15EF1D, both saved), after the
reset from the disc's initial state, which turns them on. The help player
(HelpUpdate) shows nothing while both are 0; the Options menu turns them
back on. Retail's own Challenge Mode carry-over turns them off the same
way.

## Challenge Mode keeps the Camera settings and the subtitles (2026-11-06) — built; awaiting test

Starting Challenge Mode resets the game state from the disc's initial save
(`func_00209DC0`, through the carry-over `func_00227DB0`). That save holds
every option; the reset itself keeps only the stereo setting and the two
volumes (0x15EEE8-0x15EEF0), and the carry-over puts back the cheat bytes
(gCheats 0x15EEB0, which hold the edition's 16:9, Strafing and Quick Select
pause rows) and turns the HelpDesk off. So retail's Challenge Mode starts with
the Camera page's three settings (0x15EEDC, 0x15EEE0, 0x15EEE4; save ids
0x1A, 0x19, 0x1B) and the subtitles (0x15EF40, id 0x21) at their defaults.
The edition's hook on that reset call (`ee_qs_carry_hook_c`, which already
keeps the quick-select pages, the Movie volume and the control layout) keeps
them too. Sound settings: retail keeps them, and the edition's Movie volume
with them.

## x5: no strafe in the water; the strafe while wading (2026-11-06) — built; awaiting test

**Swimming.** Holding a strafe trigger in the water turned on the strafe
camera: the swim states have their own movement cases, which no strafe hook
touches, but the follow camera's strafe block reads `ee_strafe_held`. In the
swim states (0x33-0x37), drowning (0x6A) and the surface hurt (0x75), the
triggers now do nothing at all, as for Clank.

**Wading.** R&C1's movement switch shares one case between RUN (2) and
SHALLOW_WATER_RUN (0x73); they differ in the speed table's row (wading is
slower), the splashes and the animation (the wade cycle 0x60, never the
walk/run updater). Going Commando has the same pair: its movement table
(Oozla 0x2A1CE0) sends RUN and state 0x70 to one case (0x2BBCDC), whose
strafe facing call (0x2BBFC0) tests only the strafing flag (hero + 0x1454),
which its input pass sets from L2 or R2 in any state but 0x10
(0x2B40A0-0x2B40E4). So R&C2 strafes while wading. The edition's run hooks
(turn, pivot, planar velocity) now take state 0x73 as RUN: Ratchet faces the
camera and moves along the stick at wading speed, the wade cycle under the
strafe twist.

**Wading back.** Wading plays its wade cycle (0x60), set once on entry, and
never calls the walk/run updater that holds the backpedal; neither does
R&C2's (only RUN reaches its updater: the state test at Oozla 0x2C4ADC
before the call at 0x2C4E24), so in Going Commando the wade cycle steps
forward while Ratchet strafes back. The edition departs from R&C2 there so
no foot slides: wading back plays the dry-ground backward step at the wading
speed (`wade_anim`, from the lean helper's hook, which the shared movement
case runs every frame), and the wade cycle returns when the backward stick
or the strafe ends.

## rz: the moby array in each level's own place (2026-11-07) — built; awaiting test

The moby array's record (the table, the end of the placed mobys at + 4, the end
of the array at + 0x10) is not at one address: each level program relinks that
data, and levels 0, 5, 14 and 16 have it at 0x160098 instead of 0x160058. The
edition read it at fixed addresses (`MOBY_TABLE` 0x160058, 0x16005C, 0x160068),
so on Veldin 1, Rilgar, Oltanis and Kalebo III a stand-in that lost its host
scanned a "moby" at address 0, whose pvars word at 0x78 is the kernel's
TLB-refill code on the console, and followed it as a pointer. The addresses now
come from CreateMoby's lui/lw pairs in each level (`LEVEL_DATA`
`mobys_placed_end` and `mobys_end`, tools/modseg.py). A black screen after a
death on Oltanis in a Randomizer save matches this; PCSX2 holds zeros there and
does not hang, so the console has not confirmed it yet.

## rz: a weapon's demo is staged at the find (2026-11-07) — built; awaiting test

A find's touch reaches 3 units, so Ratchet can take it in the air. Oltanis's Gold
Bolt on the narrow ledge under the Magneboot path's ice can be taken in a drop
beside the ledge. The demo was staged where Ratchet was, and
`start_vendor_exit_cutscene` put the scene on the ground below: the pit's floor,
with the camera inside the level. Afterwards Ratchet went back to his place in
the air and fell into the pit. The demo is now staged at the find itself (the
bolt, pickup or infobot, each over its floor), turned by `stage_facing` as
before. Ratchet goes back where he took the weapon only if he stood on ground
there (a `coll_line` 1 unit down from his feet hits), else onto the stage.
Tested in PCSX2 with the Suck Cannon at that bolt, taken in the air over the
drop and from the ledge.

## rz: a stand-in Gold Bolt's hold-up camera (2026-11-07) — built; awaiting test

GoldBoltUpdate's hold-up camera (func_L01_00309BB8, each frame of state 2)
circles Ratchet when the bolt's pvars + 4 and + 8 are -1, as at most of a
level's own spots; otherwise it pans between those two level cuboids. The live
stand-in bolt at a pickup or infobot is made by CreateMoby, which clears pvars,
so the camera sat on the level's cuboid 0 (on Gaspar, 176 units from the Pilot's
Helmet). The stand-in sets both to -1. Tested in PCSX2 at Oltanis's Morph-o-Ray
pickup: the camera circles Ratchet 5 units out.

## 16:9: a path camera's restored field of view (2026-11-08) — built; awaiting test

A level's path camera (Oltanis's camera 20, the shared initialize_path_camera
of Orxon and others) saves the view's +0xB0 as it starts and writes it back at
its end, recomputed through the fast sine and cosine. The 16:9 hook leaves its
widened value there (the renderers' culling reads it), recognised it only by its
exact bits, took the write-back as the game's own and widened it again: some 96
degrees instead of 80 after Oltanis's statue. A history of its last eight
widened values was not enough: while the letterbox grows and shrinks the hook
writes a new widened value every frame, and Oltanis's button cutscene, which
raises the Swingshot targets, ended with the view widened twice (+0xB0 at 1.12
for a game value of 0.63). Recognising widened values by their form, a game
value times 4/3 over the zoom of one of the letterbox's 25 steps, fixed that
but took a zoom's own values for widened ones: Oltanis's missile cutscene
stuttered as it zoomed. The hook now knows the widened value it wrote last and
remembers settled ones, written 8 frames running, with the game's values they
stand for (8 of them per level), and takes a value within 0.1% of one as that
one. A path camera saves a view that has stood (the play view, or the full bars
of the button cutscene), while the letterbox's fades and a zoom change every
frame and are not remembered. The entry above that says the hook puts +0xB0
back describes the first design; the value has stayed in the record since the
pop-in fix. Tested in PCSX2 on Oltanis's button cutscene (+0xB0 ends at 0.84)
and with zoom values between 0.45 and 0.82 written a quarter second apart, each
widened once; the missile and Orxon's gate cutscenes are not replayed.

## rz: Umbris's end with another item for Batalia's infobot (2026-11-07) — built; awaiting test

The scene controller (class 436) waits in its state 8 for the Snagglebeast dead
and Ratchet in the hangar's volume, then plays its scenes, unlocks Batalia as the
check's giver, saves and flies Ratchet to Batalia. With the check holding another
item it is held in state 8, so no scenes, no unlock and no flight, and the
hangar's infobot is taken as a world infobot.

Retail places the exit lift (class 1474) only when Umbris loads with the
Snagglebeast's trigger 2 already done, so on the visit that beat the boss the
pit had no way out: the lift's moby record is placed only once its mission is
done (flags 0x2, not 0x1). A hook on InitLevelRenderGlobals's clearing of the
moby table (+ 0xF18, after the records are found and before they are read)
adds flag 0x1 to that record, so the lift is placed on every load and hides
itself until its copy of the trigger (`mission_state`) is done; with the boss
beaten that copy is set at once, and the lift appears and carries Ratchet up.
The hangar door's force-open word (pvars + 0x3C) keeps it open then and on later
visits, and the bridge extends without waiting for the boss (pvars + 0xB0 = -1).
The two teleporter pads (class 1135), at the lift's landing and by the ship,
stay off until Ratchet stands in their cuboid 14; with the boss beaten, a pad
whose save bit is clear is switched on as that cuboid would (its save bit, then
the pad and its glow shown), so the pads are on then and at every later visit.

Tested in PCSX2 on the visit that beats the boss (trigger 2 set by hand with the
boss deleted; the fight itself is not tested): the lift placed hidden, shown at
the trigger, the infobot taken in the hangar with no flight, the lift ride to the
landing, and the top pad's teleport to the ship. On a later visit the same, with
the lift placed by retail. A first run with the boss left in its idle state 0
(never woken by its scene controller, which the harness had skipped) froze at the
pad's teleport in an effect's collision transform; with the boss deleted, as its
death leaves it, it did not.

## rz: Blarg Station's shuttle and the Rilgar infobot (2026-11-07) — built; awaiting test

The shuttle (class 1109, ShuttleUpdate) ends its ride at the woken Rilgar
infobot, and in its state 6, within 3.5 units, plays cutscene 12, deletes the
infobot, unlocks Rilgar and goes on to the Rilgar infobot's video: whatever the
check held, and the screen stayed black after them. That state is now taken
first: the infobot taken as a world infobot, or the trigger set if it is gone,
and the shuttle back to state 1. Retail's sequence plays only for Rilgar's own
infobot, not yet collected. Tested in PCSX2 with the shuttle put in state 6 by
hand: the item's banner, no cutscene, the screen as in play.
Retail's state 6 also asks for the level's music (request_music_track(0,
10)) once the warship's track has run out on the ride; taken first, the
state skipped that, and the rest of the level was silent. It asks for it
too from 2026-12-23.

## rz: a live stand-in bolt is removed off play (2026-11-07) — built; awaiting test

A Gold Bolt standing in at a pickup or infobot is a live bolt running
GoldBoltUpdate, glow included: the one stand-in with an update of its own. In any
game mode but play and an in-level cutscene (the galactic map, the flight, the
menus) it is now deleted when its update would run, and its host makes a new one
once play resumes. A Randomizer run froze twice in flights between Quartu and
Gaspar, the two planets of that seed with such a bolt (the Bolt Grabber's and the
Pilot's Helmet's); PCSX2 flew that seed's layout between them ten times without
a fault, so this is a precaution, not a confirmed cause.

## rz: Blarg Station's Hydrodisplacer sequence (2026-11-08) — built; awaiting test

Retail's Hydrodisplacer on Blarg Station ends in a sequence of its own: class
1028 (UpdateMoby_1028), once Clank is out and the Hydrodisplacer is owned, plays
the bridge scene, sets the level's trigger 1, plays the HelpDesk line about the
Hydrodisplacer, shows "You've found the Hydrodisplacer!" and saves; class 1061
starts scene 3 on the same condition. Both read the real inventory, so with the
Hydrodisplacer from another check the sequence ran as soon as Clank went out, the
check's item named "???", and with the check giving something else it never ran.
Both classes now update under the collected view, where the Hydrodisplacer is
owned once its check is collected, and the sequence's banner is the Randomizer's
for that check. The HelpDesk line still names the Hydrodisplacer. Tested in PCSX2
with Clank's mode held by hand and the check marked collected in the record: no
sequence before, the sequence and "You found the Morph-o-ray!" after; the pickup
as Clank itself is not played.

## rz: the Missions page and the map follow the checks (2026-11-08) — built; tested in PCSX2

**What it does.** In a Randomizer game the pause map's Missions page ticks a
mission when its check is collected, not when its retail reward is owned: on
Novalis "Buy Infobot from mechanic" ticks at the mechanic's check, whatever it
gave, and stays open while Aridia is unlocked by another check. A mission's
marker on the map stays until its check is collected. While a mission's check
is uncollected its texts name its reward "???" ("Buy ??? from Al", "Buy ??? for
1,000 bolts" on the map's label), and the marker of an item or an infobot shows
the map's own "?" quest marker instead of the item's icon. A reward of another
planet named in a mission is a prerequisite and stays as retail has it:
Aridia's "Use your Swingshot", Pokitaru's "Trade Raritanium for Persuader"
(the Persuader hidden, the Raritanium and its marker shown). Retail and
Challenge Mode saves are unchanged.

**How the game does it.** Each planet's missions are a list of 0x28-byte nodes
(D_001A2EF0[planet]: the short text, a reveal and a done condition, up to four
long texts and a callback choosing among them), and its map markers a list of
0x28-byte icons (D_001A2F40[planet]: the node whose status shows the marker,
the texture and frame, the label text). Mission_UpdateObjectives
(func_0020C7A0) marks each node of the planet shown (D_001A01F0 + 0x224)
hidden, open or done from Mission_CheckCondition (func_0020C940): type 1 a
planet unlocked, 2 an item owned, 3 an item "had", 6 a flag byte (0-7 the
special items), 7 a predicate (MissionCond_*), 4 and 5 level progress. A
marker shows while its node is open (Map_RefreshIcons, func_0020CDE0). The
statuses are worked out afresh whenever the pause menu opens, the Missions
page opens or the map changes planet, and are never saved. 89 nodes, 95
icons; every level program holds the same tables, relocated.

**How.** The five calls of Mission_UpdateObjectives in each level program run
it under the collected view (src/randomizer_play.c) of the planet shown, as a
giver's update does: a byte naming one of that planet's checks' retail rewards
reads whether the check is collected, any other byte the truth; the
predicates read the same bytes. The planet shown is `LEVEL_DATA` `map_state`
+ 0x224 (tools/modseg.py), from the update's own lui/addiu.
tools/gen_randomizer.py reads the executable's mission tables and lists each
text that names a reward with the rewards its mission's conditions name (a
label: its marker's mission's, and the reward its icon shows), and the
markers whose icon is a reward's: 16 item icons (0xEA60 + item, the special
items' 0xEAC8/0xEAC9 frames) and 3 infobot markers (0xE99A frame 4, the
mechanic's, the deserter's, the scrap merchant's). In the pause menu
ee_rz_redact_c (src/randomizer_text.c) hides, in a listed text, the name of
each of its rewards that is an uncollected check of its planet. The match
ignores case, hyphens, spaces and the colour codes, at word boundaries,
because two Pokitaru texts spell their reward their own way ("Buy
Thrusterpack from Bob", "Help owner for O2 mask"); the redaction buffers grew
to 384 bytes for the longest mission text (318 bytes). DrawMapView's five
GetIconFrame calls (func_00205E70; src/randomizer_map.c) give a listed
marker of the map's planet the quest marker (0xE99A frame 2) while its reward
is hidden, and take the item icons' dark backdrop (the icon's flags & 0x40)
off for that time.

**Tested in PCSX2 over PINE.** A Python model of Mission_UpdateObjectives
first matched retail on a Challenge Mode save in 144 cases: every planet, and
every condition's source byte flipped one at a time. With a Randomizer record
in that save, 360 cases matched the collected view's model: each check of
each planet in the four states of reward owned and check collected, and every
source flipped; the remap changes a status in 329 of them. On the Randomizer
test save itself, Novalis's three missions show ticked with Aridia and Kerwan
locked. The retail save runs the update with nothing redacted and no marker
changed. The "???" texts and the quest markers show on Kerwan, Novalis, Orxon
and Pokitaru, and go once the checks are collected. Untested on the PS3.

**Known limit.** A few French, German, Spanish and Italian texts spell a
reward differently from that language's item name ("Infobot" where the French
name is "Inforobot", "Grindboots" in German labels, Spanish labels written in
Italian), so the name shows there: 18 texts. Hiding them needs per-language
spellings cut from the player's disc, a new kind of step in the installer's
word recipe (installer/core/src/fill.c).

## rz: a weapon's demo faces the most room around Ratchet (2026-11-13) — built; tested in PCSX2

`stage_facing` took the first of its 16 facings whose eight camera-path lines
hit nothing, and drew those lines from the find's height. A find floats over
its floor (Eudora's Gold Bolt by the ship 2.7 units over a slope), while the
scene plays on the floor, so lines drawn over a rising slope came out clear
and the scene's camera went into the hill; and a facing clear to 4.6 units
can still put the camera in a tree's leaves, which have no collision for
`coll_line` to hit.

The demo now faces the most room. A line straight down from the find finds
the floor (`floor_below`), and one `coll_line` per facing, 1.6 units over
that floor, measures how far the level lets it go, up to 12 units: the point
hit is in coll_line's result record (`LEVEL_DATA` `coll_hit`,
coll_hit_result + 0x20, from coll_line's own lui/addiu). The stage faces the
middle of the widest run of neighbouring facings open to 12 units; where none
is (a find in a pit or on a narrow ledge), the middle of the widest run open
to 4.6 units, the camera's own reach; of runs as wide, the one nearest the
play camera's side. The facing picked is then checked along the camera's whole
path with the eight lines as before; if blocked, the 4.6-unit pick is tried,
and failing both the facing that reaches farthest is taken. That is 17 lines
plus 8 per check, against up to 128 before. `ee_debug_rz_reach` holds the
last demo's 16 reaches and the rule that picked its facing, for PINE.

Tested in PCSX2 with the Blaster at Eudora's Gold Bolt by the ship (Ratchet
on the open slope, the ship behind him) and Oltanis's Gold Bolt on the ledge
under the Magneboot path's ice (open sky and the towers behind him).

## The Monsterpedia (2026-11-14) — built; tested in PCSX2 on the Goodies page; of its move to Help (2026-11-21) the row, its picture and the page's opening are

**What the player gets.** The pause menu's Help, which every game has from its start, lists "Monsterpedia"
first, above Help Log, with no condition, so the page can be read in a first playthrough. The page shows one enemy in six
boxes: the title; the enemy's Health, Armor and Toughness bars, its size, its home planet and how many have
been killed; its picture; its name; its description, which scrolls round and round when it is longer than the box, starting half the box down; and the
buttons, Circle and Cross for the previous and next enemy, Triangle to leave. Only enemies killed at least once
are listed, in the table's order, as Going Commando skips an entry whose count is zero; with none the description
box reads "No enemies defeated yet." Fifty-eight entries: Horny Toad, Electroid, Birdbot, Peckbot, Sandshark,
Sandshark Nest, Constructo Bot, Robomutt, Sentry Robomutt, Blarg Commander, Blarg Heli-Commander, Mine Layer,
Blarg Generator, Blarg Trooper, Sawbot, Axebot, Big Axebot, Blarg Space Commando, Alien Swarmer, Alien Snapper,
Alien Queen, Amoeboid, Extermibot, Extermitank, Sharkigator, Bomb-o-matic, Homing Mine, Machinegun Turret,
Blargian Snagglebeast, Scoutbot, Blarg Paratrooper, Cannonball Tank, Bolt Thief, Seeker, Chomper, Toxic Crab, Darter, Screamer, Blarg Saucer, Puffoid, Psy-tcopus, Anklebiter,
Robosquawker, Blarg Gunner, Blarg Space Fighter, Qwark's Starfighter, Minibomber, Plasmabot, Machinegun Turret v2,
Blarg Heavy Interceptor, Sentry-bot, Ultra-Mech Unlimited, Blarg Elite Commando, Blarg Armed Transport, Test Dummy,
Rocket Tank, Dark Gadge-Bot and Ultra Drek-Mech, each with its picture. The last is the Ultra Supreme
Executive Chairman Drek-Mech (Limited Edition): the name box holds about twenty characters, so the entry's text
carries the full name. English only.

**The entries.** `text/monsterpedia.tsv` holds a row per entry: its slot, name, the moby classes that count
for it (up to four, as in Going Commando's table), size, home planet, the three bars (0-100), its picture's file
and its text. A slot is the entry's kill count in the save and is never reused. `tools/gen_monsterpedia.py`
makes the disc file `monsterpedia.bin` (an index of 16-byte records and strings, then a 256 x 256, 256-colour
picture per entry, each from a sector boundary, in the layout load_texture_file reads the menus' streamed
images) and `build/modseg/gen_monsterpedia.c` (the class table and the sector counts). A picture is a PNG with a
transparent background in `art/monsterpedia/` (up to 512 pixels on its longer side, which keeps each file under the game-data check's 256 KiB). The tool trims its
transparent border and fits it whole into the picture box's inside, proportions kept and centred, so a tall
picture has space at its sides and a wide one above and below. The box keeps 14 of the menu's pixels clear on
each side (`PICTURE_MARGIN`), and a menu pixel is 7/6 as wide as it is tall on the screen (512 x 448 fills a
4:3 picture), so the inside is 1.28 times as wide as it is tall (`PICTURE_ASPECT`); the fitted picture is
stored stretched over the square texture and the page draws the texture over the whole inside. The texture
has 256 colours, which `reduced()` chooses: the group of colours that differs most over the most pixels is split
at its mean until there are 255 groups, each one palette entry, with colours compared premultiplied by their
alpha. A median cut of the widest group (the first build's) spent the palette on stray colours and left smooth
surfaces in visible bands: over the page's panel its error was 6 to 11 levels RMS a channel against 3 for this
one, on the four pictures measured (Homing Mine, Amoeboid, Blargian Snagglebeast, Horny Toad). Error diffusion
on top did not lower it and is not used. An entry without a picture gets a placeholder card, and the tool names
it.

**Counting.** Every enemy's death passes through SetDeathBits(moby, flags, path) (`func_L00_002584A8`), which
records a placed moby as killed and drops its bolts. It begins with a debug print of the moby's class, save id
and bolt value through STUB_printf (`func_001E9730`), which does nothing in a retail build; that call, at + 0x4C
(`EE_SITE_DEATH_REPORT`), goes to `ee_monsterpedia_kill` (feature `monsterpedia` of `tools/overlay_patch.py`, 19
words). It comes before SetDeathBits returns early for a moby the level did not place, so spawned enemies count.
The hook needs no level, so it is entered directly, without a trampoline. A class in the table adds one to its
entry's count, a u16 that stops at 9999. Kills count in every playthrough, the first included. This is a new call-site patch, one of the mechanisms AGENTS.md lists as debt.

**The Machinegun Turret's stun.** No hit destroys Umbris's Machinegun Turret (class 1126): damage stuns it, it
sinks and rises again. Its update (`func_L07_0031B620`) reports each stun with SetDeathBits(turret, 0, -1), as
a death would be. That call, at + 0x9C (`EE_SITE_TURRET_STUN`, level 7 only), goes to
`ee_monsterpedia_report_only_umbris`, which makes the call with the count held off, so the report and its bolts stay
as retail's. The Morph-o-Ray turns a turret into a chicken through SpawnMoby270 (`func_L00_002CA728`), which
reports the turret to SetDeathBits itself: that is the turret's only count. This is a new call-site patch, one
of the mechanisms AGENTS.md lists as debt.

**The Seeker's own detonation.** A Gaspar Seeker (class 52) that has chased the player for three seconds
detonates by itself: its update (seeker_update, `func_L09_002C6B30`) moves to its state 7 when the chase timer
runs out and reports with SetDeathBits(seeker, 0, -1), as its hit handling does for a kill. That call, at + 0x7BC
(`EE_SITE_SEEKER_DETONATION`), goes to `ee_monsterpedia_report_only_gaspar`, which makes the call
with the count held off, so the report and its bolts stay as retail's and only a Seeker the player destroys
counts. Kalebo III's level program carries the same routine for its Seekers, and the same call there goes to
`ee_monsterpedia_report_only_kalebo_iii`. This is a new call-site patch, one of the mechanisms AGENTS.md lists as debt.

**The Psy-tcopus's burst.** Pokitaru's Psy-tcopus (class 1231) reports one kill twice. Its hit handling
(handle_psytcopus_hits, `func_L11_00311B60`) reports the fatal hit with SetDeathBits and knocks it back in its
state 8; its update (psytcopus_update, `func_L11_00311648`) reports again when the knockback ends and it
bursts. That second call, at + 0x4E8 (`EE_SITE_PSYTCOPUS_BURST`, level 11 only), goes to
`ee_monsterpedia_report_only_pokitaru`, which makes the call with the count held off. The update's other report, at
+ 0x474 in its state 7, is a Psy-tcopus knocked out of its area by a hit that was not fatal: that one is its
only report and counts. This is a new call-site patch, one of the mechanisms AGENTS.md lists as debt.

**The Plasmabot's burst.** The Plasmabot (classes 28 and 211, on Oltanis and Quartu) reports one kill twice in
the same way. Its hit handling (process_plasmabot_hit_reaction, `func_L14_002B41B0`) reports the fatal hit and
knocks it back in its state 11; its update (plasmabot_update, `func_L14_002B2A28`) reports again when the
knockback ends and it bursts, with one call while the player is in a ship and one on foot. Those two calls, at
+ 0xD4C and + 0xD60 (`EE_SITE_PLASMABOT_BURST_SHIP`, `EE_SITE_PLASMABOT_BURST`), go to
`ee_monsterpedia_report_only_oltanis` and `ee_monsterpedia_report_only_quartu` in their levels. A Plasmabot
whose fatal hit sends it to its state 12 bursts without a second report. These are new call-site patches, one of
the mechanisms AGENTS.md lists as debt.

**One function a level.** The calls that are passed on without a count go to
`ee_monsterpedia_report_only_<planet>`, one function for each level that has such a call, because the passing
on needs the level's own SetDeathBits and the level's number in memory changes during a load while the old
level still runs.

**Pokitaru's Saucers.** The Blarg Saucer has two classes. Orxon's (1229) reports its death through SetDeathBits
in its update (BlargShipUpdate, `func_L10_002E5E48` + 0xDF0) and counts with no patch. Pokitaru's (1319), met in
the jet fight and over the resort, does not: its hit handling (update_moby_hit_stats_and_state,
`func_L11_0031B630`) puts it in its falling state at the first hit of any weapon and, where that changes the
state, blends in its fall's animation over scale_ticks(10). That call, at + 0x1AC
(`EE_SITE_SAUCER_DOWNED`, level 11 only), goes to `ee_monsterpedia_saucer_downed`, which counts the class and
makes the call. A Saucer that crashes in its own attack dive takes the routine's other path (+ 0x238) and is not
counted. Kills made from the jet count like any other: nothing in the count asks what the player is flying.
This is a new call-site patch, one of the mechanisms AGENTS.md lists as debt.

**Where the counts are saved.** In the save's twentieth level page (`EE_KILLS_PAGE`, page offset 0x704, 126
slots), which goes to the card with every full save and, after a kill, with the game's next autosave, like the
bolt multiplier's death counts. A new game starts them at zero with the rest of the page, and so does Challenge
Mode, whose carry-over resets the level pages: each playthrough fills the page again, as in Going Commando.

**Drek's fight.** Neither Drek's mech (class 1422) nor the gadgebots it launches (class 1906) die through
SetDeathBits, so each is counted where its own update decides the death, on level 18 only. The mech's update
(drek_final_boss_robot_update, `func_L18_002F4050`) starts the cutscene of its fall with start_scene(3) in its
state 0x1B, once per win, and then hands the arena back for the slam on the Deplanetizer's lock: that call, at
+ 0x2D74 (`EE_SITE_DREK_FALLEN`), goes to `ee_monsterpedia_drek_fallen`, so the entry is on the page while the
player still stands in the arena. A gadgebot's hit handling (update_gadgebot_damage_target_and_glow,
`func_L18_002FD5C0`) picks one of its two deaths with random_integer_below(2) once a hit takes its health to
zero: that call, at + 0x210 (`EE_SITE_GADGEBOT_DEATH`), goes to `ee_monsterpedia_gadgebot_death`. A gadgebot
that falls off the arena without being hit is not counted. Going back in time after the win
(process_global_state_flags, `func_002232E0`) restores the whole game state from the menu system's snapshot,
made before the fight, with memcard_RestoreGame, and saves it; every level page comes back with it. That call,
at + 0xCC (`EE_SITE_TIME_WARP`), goes to `ee_monsterpedia_time_warp`, which keeps the kill counts across the
restore, so the mech's and the gadgebots' entries stay. These are three new call-site patches, one of the
mechanisms AGENTS.md lists as debt. Not yet tested in the game.

**The file on the disc.** The mod segment has no room for pictures (about 2.8 KB is left under its limit with
this feature in), so the page's data is a file of the edition's own. The installer puts it in the sectors after
the boot executable's, which follow the retail disc's, and writes its first sector into the segment's
`ee_monsterpedia_sector` (edition.json's `monsterpedia_word`); the HelpDesk lines follow it. `tools/install.py`
and the installer core (`installer/core/src/build.c`, both its one-pass and its copy-and-patch routes) place it
the same way. The payload carries `monsterpedia.bin`.

**The row.** The Help page (`D_001CFC18`) is a title, a description label, a streamed picture of the selected
row, a text list and the button box. The list's rows (`D_001CFD60`: Help Log, Controls, Moves, Weapons, Gadgets)
are five rows and their terminator with nothing spare, and the label reads its text ids from a table beside it
(`D_001CFDA8`), by the selected row. The game builds the menu's 14 panels after the pause menu opens. So the
first frame the front page
draws (`ee_rz_pause_row_c`, the hook the save pages' name box already uses) points the list and the label at
copies in the segment that hold one more row, first, and then the game's. The picture box streams the picture
numbered like the selected row from a table of {sector, sectors}, the disc's `help_ss` entries
(update_menu_resource_stream), so it is pointed at a copy of that table with the Monsterpedia's picture first.
That picture is `art/monsterpedia/help_row.png`, which the generator stores after the entries' pictures in
`monsterpedia.bin`: cut to the box's proportions and reduced to 147 x 133, the part of a texture the box draws
(the game's Help pictures' size), in the top left of a 256 x 256 texture. The game's Help pictures are
compressed on the disc and the box's flag 0x20 says so: a read lands at its buffer's end and is decompressed to
the start when it ends. The Monsterpedia's picture is stored as it is drawn, so the box's update
(`image_update`) runs each step with the flag as the picture that step concerns needs it: the one whose read
the box waits for, otherwise the selected row's. The
page's six boxes morph from where the Help page leaves its panels, and Triangle goes back to Help.

**The page.** A page is 14 panels (mobys of class 0x472, each playing the page's sequence for it) and a box
(MenuScreen) per panel in use; draw_pause_menu_pages gives each box a render target of its own, calls its draw
in the box's coordinates and copies the result onto the panel. The page's six sequences are built as the title
screen's Goodies pages build theirs (`build_morph`, src/goodies.c): each morphs from where the Goodies page
leaves that panel to its place here, in sequence ids no page of the game plays (139-141, 183, 184, 174), kept in
six copies of the sequence store that the title's pages and the name box's fit never take (`ee_pause_panel`).
The menu's screen is 512 x 448 with the sequences' origin at its centre; a unit across is 1/49.7 of a pixel and
a unit up 1/42.7 (measured on the Goodies page's boxes), which places the boxes from the mock-up's pixels. The
title is a copy of the Goodies title label; the rest are drawn with the menus' routines: FontPrintLarge,
FontPrintSmall, FontPrintCenter and FontPrintCenterLarge, font_print_window_regular for the wrapped and clipped
description (measured first; a longer one scrolls as the menus' labels do, draw_menu_label: 3/16 of a pixel a
frame from half the box down, followed by itself after three lines' gap), append_screen_rect_packet
for the bars in the Sound page's slider colours, and load_texture_file with DrawTexturedQuad for the picture.

**Reading the disc.** The page's enter takes two of the menu's stream buffers, one for the index and one for
the picture shown, and its leave gives them back (the Goodies picture releases its two as it leaves). The reads
are start_audio_stream_read's, one at a time while cd_read_active is clear, as the streamed pictures do them.

**Tested in PCSX2** (a copy of a card with Challenge Mode saves; slot 4 loaded on Aridia). Sandsharks and a
Constructo Bot killed with the wrench and a weapon counted 2 and 1. Goodies lists the row last, with its
description and an empty picture box; the page opens with the six boxes as in the mock-up, in 16:9 and in 4:3,
and closes with Triangle, Start and back through Goodies. With no kills the page shows the empty message. The
game saved from the pause menu and loaded again brings the counts back (the count was cleared in RAM in
between). With counts for two more entries written into RAM, Circle and Cross step through three entries both
ways and each picture is read as its entry shows. The title screen's Goodies pages still build (25 of the 30
shared sequence copies in use). The installer core's one-pass image has the Python installer's SHA-256.

The seven pictures, measured in 16:9 screenshots against their sources (width over height of what each shows):
on-screen over source is 1.00 to 1.02 for all seven (it was 1.19 with the texture drawn as a square of menu
pixels).

With the row under Cheats (2026-11-21): the rows on both sides show their own pictures and descriptions, a
locked row shows the locked picture, Cheats and Cinematics open their pages, and a six-line description
scrolls through its end into its next round.

The six entries added 2026-11-21, on a Challenge Mode save flown to each planet: kills counted for Robomutts
(573), Blarg Commanders (574) and a Mine Layer (578) on Kerwan, Blarg Generators (1885) on Gaspar and Sentry
Robomutts (1382) on Drek's Fleet; the six pages show their pictures, names and texts. No Heli-Commander
(631, 326, 233) or class 455 was alive where the levels start, so their kills are not seen to count yet.

In Help (2026-11-21, a save on Quartu with no kills): the row is first, with its description and its picture;
the five rows of the game show their own pictures after it, also when the selection moves on before a picture
has finished loading; Cross opens the page, which shows the empty message, and Triangle comes back to Help with
the row's picture again.

The four entries added 2026-11-22 (Blarg Trooper, Sawbot, Axebot, Big Axebot), on a save loaded into each
planet: kills counted for Blarg Troopers (427), Sawbots (340), Axebots (563) and Big Axebots (217) on Eudora, a
Blarg Bombthrower (333) on Batalia and Blarg Troopers (294) on Hoven, the last two in the Blarg Trooper's
entry; the four pages show their pictures, names and texts. The Hoven count rose by 8 while three troopers were
attacked in turn among 23, so one count per kill is not confirmed there.

The four entries added 2026-11-22 for the Blarg station (Blarg Space Commando, Alien Swarmer, Alien Snapper,
Alien Queen), on a save loaded into it: kills counted for Alien Swarmers (827), Blarg Space Commandos (1068) and
an Alien Snapper (1048); the four pages show their pictures, names and texts (the Queen's with a count written
into RAM). The Alien Queen's kill is not seen to count: she dies through SetDeathBits in her own update
(update_alien_queen_hit_response_and_recovery), and the fight was not played to its end. No class 1262 was alive.
A fact whose value does not fit beside its label ("Homeworld:" and "Nebula G34") shows the value on a line of
its own under it, measured with measure_text_width in the small font's table (`small_font_metrics` of
`tools/modseg.py`'s LEVEL_DATA); a short value stays beside its label.

The three entries added 2026-11-22 for Rilgar (Amoeboid, Extermibot, Extermitank), on a save loaded into it:
kills counted for Amoeboids and Extermibots (623); the three pages show their pictures, names and texts (the
Extermitank's with a count written into RAM). The
Extermitank's kill is not seen to count: it dies through SetDeathBits in its own update
(handle_extermitank_hits_and_sync_children), and none was destroyed.

**Amoeboids.** The entry counts what the game reports. A hit takes one health from an Amoeboid
(process_amoeboid_hits_and_update_targeting, in Novalis, Rilgar and Pokitaru). With health left it splits: two
smaller ones wake, and it reports its own death to SetDeathBits, which counts. With none left it is deleted
without a report, so the smallest ones' deaths do not count. An Amoeboid of any size turned into a chicken
reports its death from the Morph-o-Ray's code (spawn_morphoray_chicken) and counts. Tested on Rilgar: three
large Amoeboids (572) attacked in turn added 12 to the entry; which reports made up the 12 is not checked. The
Morph-o-Ray on an Amoeboid is not tested.

The four entries added 2026-11-25 for Umbris (Sharkigator, Bomb-o-matic, Homing Mine, Blargian Snagglebeast),
on a save loaded into it: eight Bomb-o-matics (1041) destroyed one at a time added one each, and three
Sharkigators (1059) shot added one each. A Homing Mine (1110) destroyed by a hit counts (one seen); one that
explodes on touching something or runs out of time is deleted without a report to SetDeathBits
(homing_mine_update) and does not count, as six set off by standing beside them showed. The four pages show
their pictures, names and texts, the Snagglebeast's with a count written into RAM; its name fits its box. The
Snagglebeast's kill is not seen to count: it reports to SetDeathBits when its last health goes
(snagglebeast_update, state 14), and the fight was not played. Sharkigator class 35 is not seen in the level.

The Machinegun Turret, added 2026-11-28, on a save loaded into Umbris. Before the stun's hook, a turret turned
into a chicken with the Morph-o-Ray counted and so did a stun (played by hand). With the hook, two turrets
stunned with the wrench (state 1 to 3) left the count at 0 and a Bomb-o-matic destroyed afterwards still added
one to its own. The Morph-o-Ray's count with the hook in place and the turret's page are not tested.

The four entries added 2026-11-28 for Batalia (Scoutbot 252, Blarg Paratrooper 1023, Cannonball Tank 253, Bolt
Thief 452, 923, 1401), on a save loaded into it. Scoutbots and both Paratroopers add one each as they are
destroyed. The tank's damage routine (`func_L08_002D5FA8`, called by its update on itself) has two stages: the
first time its health runs out the turret comes off and the tank drives on with 6 health (state 99), and the
second time it reports to SetDeathBits and is deleted. One tank taken through both with the Devastator, its
health held low, counted nothing at the first stage and one at the second. Of three Bolt Thieves (452), the two
destroyed added one each; the one that got away is deleted at the end of its escape path without a report
(Batalia_BoltThiefUpdate, state 5) and does not count. The four pages show their pictures, names and texts.
Bolt Thief classes 923 and 1401 are not in the level and are not tested.

The two entries added 2026-12-22 for Gaspar (Seeker 52, Chomper 193, 1445), on a save loaded into it. A Seeker
destroyed by a hit adds one. A Seeker left to chase for its three seconds detonates by itself: before the
detonation's call was redirected that added one with no attack made, and with `EE_SITE_SEEKER_DETONATION` in
place it adds nothing, while destroyed Seekers still count. Chompers (193) add one each as they are destroyed;
class 1445 is not in the level and is not tested. Gaspar's Blarg Paratroopers (1023) and Blarg Generators (1885)
add to the entries they already had. Both new pages show their pictures, names and texts, and the eight entries
whose pictures were replaced the same day (Horny Toad, Electroid, Birdbot, Sandshark, Constructo Bot, Sawbot,
Axebot, Bolt Thief) show the new ones.

The six entries added later that day for Orxon and Pokitaru (Toxic Crab 1202, Darter 1199, Screamer 1196, Blarg
Saucer 1229 and 1319, Puffoid 1246, Psy-tcopus 1231), on saves loaded into each level. Screamers, Darters, Toxic
Crabs and Puffoids add one each as they are destroyed. A Psy-tcopus added two before its burst's call was
redirected and adds one with `EE_SITE_PSYTCOPUS_BURST` in place. Two Orxon Saucers shot down in play added two.
A Pokitaru Saucer destroyed with the Visibomb added nothing before `EE_SITE_SAUCER_DOWNED`; with it, three
destroyed in play added three. The jet fight itself is finished on the test save and was not flown: its Saucers
are the same class through the same hit handling. All six pages show their pictures, names and texts, and so do
the six entries whose pictures were replaced (Big Axebot, Alien Swarmer, Alien Snapper, Alien Queen,
Bomb-o-matic, Blarg Paratrooper). The build these last tests ran on has the mod segment at its base of 0x96000.

The Anklebiter's entry (class 238), added 2026-12-23, on a save loaded into Hoven: Anklebiters add one each as
they are destroyed, and its page shows its picture, name and text. One drawn into the Suck Cannon is not a
death and was not tried. The Heli-Commander's page shows its new picture. Hoven's turret aims at class 326
(reservoir_turret_planetbuster.c), which is in that entry and reports through SetDeathBits; the turret section
spawns none on a save that has finished it, so no turret kill has been seen to count. Class 336, the
helicopters that fly Hoven's fixed paths, is background traffic and belongs to no entry.

The last fourteen entries (slots 44-57), added 2026-12-23, on saves loaded into their levels, each kill set
against the deaths seen in the moby table. Counted one for one: Robosquawkers (63, Gemlik), Plasmabots (28, Oltanis
and Quartu) with their burst's calls redirected, where each had added two before, Sentry-bots (44, Drek's fleet),
Kalebo III's Chompers (1445) and a Rocket Tank (1454, Veldin) destroyed with the Devastator. A Test Dummy (541)
adds one each time it is destroyed: it has several lives, and one destroyed by another dummy's fire reports the
same way and counts. Not seen to count, because the test script could not destroy them: the Blarg Gunner (36,
spawned by its turret, none in the table at the level's start), the Blarg Space Fighter (101, 111), Qwark's
Starfighter (388), the Minibomber (31), the Machinegun Turret v2 (30), the Blarg Heavy Interceptor (8), Plasmabot
class 211, the Ultra-Mech Unlimited (491), the Blarg Elite Commando (638) and the Blarg Armed Transport (1356).
Each of these has one call of SetDeathBits in its update or hit handling. A Kalebo III Seeker did not start its
chase in the test, so the detonation's redirection there is untested. All sixteen new or changed pages show
their names, pictures and texts.

**Not tested.** The pictures' proportions in 4:3, the Challenge Mode
carry-over of the counts, a retail game loading a save with counts, the installer core's copy-and-patch route,
the PS3 builder and the console. The kills of Horny Toads, Electroids, Birdbots, Peckbots and Sandshark Nests
have not been seen to count: about twenty enemy updates call the bolt drop without SetDeathBits, and any of
these that does needs its own check.
