# Ratchet & Clank: Executive Edition (PAL)

A definitive-style edition of Ratchet & Clank (2002, PS2) within PS2
hardware limits, built on the [OpenRAC](https://github.com/OpenRAC/OpenRAC)
decompilation. You build it yourself from your own discs: this repository
holds only the edition's code, tools and notes, never game data.

## What's in it

### New features

- **Charge Boots.** Going Commando's Charge Boots, model and all. Double-tap
  R1 or R2 (the crouch buttons; R2 only while it isn't strafing) and keep
  holding it to charge: a fast dash with blue jets that smashes crates and
  bonks off enemies and walls. Unlock them in Challenge Mode with
  a new cheat: crouch for a second, back flip, back flip, Comet-Strike,
  Hyper-Strike, Hyper-Strike. Switch them on or off in Goodies → Cheats.
- **Strafing on L2 and R2.** Hold either trigger and Ratchet keeps facing
  where the camera looks, as in Going Commando. He side-flips, strafe-jumps,
  backpedals with his gun held up and stops on the spot. L1 and R1 still
  look and crouch. Switch it on in Options → Controls (off by default, so L2
  and R2 work as in the original game). The first time you switch it on,
  the HelpDesk explains it when you go back to the game.
- **Future control layout.** Options → Controls → Control layout: Classic
  (the original game's buttons, the default) or Future, closer to the later
  games: crouch, the Hydro-Pack's jets and the double taps of the
  Thruster-Pack and the Charge Boots on R2; R1 fires and uses gadgets, as
  Circle still does; strafing on L2 alone. Button prompts follow: weapons
  show R1, gadgets keep Circle, and in English the HelpDesk speaks new
  versions of its lines for the moves and weapons whose buttons changed. Giant
  Clank, the hoverboard and the menus keep the original buttons.
- **Three quick-select pages.** With the ring open, R1 and L1 turn between
  three pages of eight slots. In the pause menu's Quick Select tab, Square
  changes the page. Your saves still load in the original game.
- **Quick Select pause.** A new row on the Controls page in Options. Turned on, the game
  stops while the quick-select ring is open, as in the sequels. Off by
  default.
- **Movie volume.** A new orange slider on the Sound page, in the pause
  menu and on the title screen (Options → Sound), for the sound of movies,
  prerendered cutscenes and in-level cutscenes, which the original game ties
  to the Sound effects volume. Saved with your game; until you set it, it
  matches your Sound effects volume.
- **16:9 widescreen.** A new row on the Camera page (Options → Camera), and
  on the title screen's Video page (Options → Video).
  Turned on, the game fills a widescreen TV (set your TV, or PCSX2's aspect
  ratio, to 16:9): you see more to the sides, nothing is cut off at the top
  or bottom, and the HUD sits in the corners without being stretched.
  Menus and the vendor keep their shape. Cutscenes, movies and the story's
  title cards keep their original framing, with black bars at the sides.
  The title screen and its menus change too. Saved with your game; off by
  default.
- **Moving out of the Comet-Strike.** Once the wrench has left Ratchet's
  hand, push the stick to run or press X to jump, as in Going Commando.
  Until he has caught it again he cannot swing, Hyper-Strike or throw.
- **A richer Metal Detector in Challenge Mode.** Buried bolt stashes pay out
  far more in Challenge Mode and in Randomizer saves, so hunting them down
  is a real way to save up for the RYNO and the Gold Weapons, rather than
  farming bolts.
- **Monsterpedia.** Going Commando's enemy encyclopedia, in the pause menu's
  Help: every enemy you have defeated, with its strengths, its homeworld,
  how many you have killed and a few words about it. Kills are counted from
  your first playthrough on.
- **Commercials.** The three TV ads from the American release, in Goodies.
  They unlock with all ten Gold Weapons, along with the 'Making Of' video.
- **GADGETRON.** Kalebo III's rotating sign reads GADGETRON, as in the
  American release, instead of the PAL release's GALACTRON.
- **Randomizer.** Beat the game (or have a Randomizer save on the card)
  to unlock Goodies on the title screen, where you can start a Randomizer
  save: the infobots, gadgets, weapons and Gold Bolts are shuffled across
  the galaxy, and every seed can be finished. A Gold Bolt or an item lying
  in a level that holds an infobot shows an infobot, and picking it up
  skips the usual animation. A seed code lets you replay or share a
  layout. Its Options page sets the starting planet: Novalis
  (the default, past the tutorial with 750 bolts), Veldin (the original
  start) or a random planet. Start alone skips cutscenes, as in Challenge
  Mode.

### Fixes to the original game

- **Health display.** With 5 or 8 health orbs (Premium or Ultra Nanotech),
  the lower row's dark backing sat halfway under the top row. Each row now
  sits on its own backing.
- **Gadgets page preview.** Moving the cursor from an empty slot to an item
  no longer flashes the empty slot's item for a frame.
- **Oltanis's lightning.** The lightning strikes and thunder over Oltanis
  stopped for good after the first visit's arrival scene: after dying,
  loading a save or coming back later, the sky stayed quiet. They now run
  whenever you are on the planet.

Some of these are still being tested. [docs/FEATURES.md](docs/FEATURES.md)
has every change in full detail, with its status.

## What you need

**Discs** (your own rips, as `.iso`):

| Disc | Serial | Used for |
|---|---|---|
| Ratchet & Clank, PAL | SCES-50916 | the game itself |
| Ratchet & Clank: Going Commando, NTSC-U | SCUS-97268 | the Charge Boots model and Ratchet's strafe animations, taken from R&C2 |

**Software** (Windows is the tested platform):

| Dependency | Why |
|---|---|
| [Git for Windows](https://git-scm.com/download/win) (Git Bash) | all commands below run in Git Bash |
| [Python](https://www.python.org/) 3.10 or newer | every pipeline step |
| The edition's fork of [OpenRAC](https://github.com/OpenRAC/OpenRAC): [stephen-cli/OpenRAC](https://github.com/stephen-cli/OpenRAC), branch `executive-edition` | builds the game's executable from source |
| The SN ProDG toolchain mirrors: [SN-Systems-ProDG_for_PS2_3.01](https://github.com/AngheloAlf/SN-Systems-ProDG_for_PS2_3.01) and [sce_ps2_sdk_24](https://github.com/AngheloAlf/sce_ps2_sdk_24) | the PS2 compiler, assembler and linker the game was built with |
| [CMake](https://cmake.org/), [Ninja](https://ninja-build.org/) and a C11 compiler ([Visual Studio Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/) or GCC) | to build the installer core, which compresses the levels' data, makes the HelpDesk lines and converts the boots and the sign |
| [PCSX2](https://pcsx2.net/) (optional) | to play the result |

## Build the edition, step by step

Put the two repositories side by side, in a short path (the PS2 toolchain's
`make` fails on long paths):

```
C:\rac\OpenRAC
C:\rac\rac-editions
```

**1. Get the code.**

```sh
cd /c/rac
git clone -c core.autocrlf=false -b executive-edition https://github.com/stephen-cli/OpenRAC.git OpenRAC
git clone https://github.com/stephen-cli/rac-editions.git rac-editions
python rac-editions/common/deps.py check   # at the commit rac-editions/deps.json pins?
cd OpenRAC
git submodule update --init --depth 1 games/rac1/decomp   # the PAL decompilation, OpenRAC's submodule
git -C games/rac1/decomp config core.autocrlf false       # the submodule does not take the clone's setting:
git -C games/rac1/decomp rm -q --cached -r .              # check its files out again
git -C games/rac1/decomp reset -q --hard                  # without Windows line endings
python tools/sources.py apply rac1/decomp                 # OpenRAC's changes to it, the edition's two disc tools among them
cd ..
```

`core.autocrlf=false` matters: Windows line endings break OpenRAC's linker
script and the decompilation's libgcc sources. If `check` names a different
commit, check it out (`git -C OpenRAC checkout <commit>`) before the
submodule's commands.

**2. Give OpenRAC your discs and the toolchain.**

```sh
cp "/path/to/Ratchet & Clank (PAL).iso" OpenRAC/baserom/
cp "/path/to/Going Commando (NTSC-U).iso" OpenRAC/baserom/SCUS_972.68.iso
git clone https://github.com/AngheloAlf/SN-Systems-ProDG_for_PS2_3.01 OpenRAC/toolchains/sn-prodg-3.01
git clone https://github.com/AngheloAlf/sce_ps2_sdk_24 OpenRAC/toolchains/sn-prodg-24
cd OpenRAC
python tools/openrac.py discs              # should name your PAL disc
python tools/openrac.py setup rac1/pal     # places the disc, its executable and the toolchain (a symbolic link: turn on Windows Developer Mode)
cd games/rac1/decomp
pip install -r requirements.txt
bash tools/setup_asm.sh                    # disassembles your executable
python tools/overlays.py dump              # extracts each level's code from your disc
cd /c/rac
```

**3. Build the installer core and the edition.**

```sh
cd rac-editions
cmake -S installer/core -B installer/core/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build installer/core/build
python editions/rac1-executive/tools/release.py
python editions/rac1-executive/tools/install.py
```

The installer core (`installer/core`, C) holds the tools `install.py` runs
for the heavy work: `rac-wad` compresses the levels' data, `rac-vag` makes the
HelpDesk lines, `rac-moby` converts the Charge Boots from Going Commando and
rebuilds Kalebo III's sign, and `rac-levels --check` checks that every level's
patched data still fits in its sectors on the disc. `release.py` takes about five minutes. It compiles the game
from source, checks it against your disc, builds the edition's code and
writes what a release ships to `build/payload`. `install.py` makes the disc
image from that and your two discs, as a player's installer does, in about a
minute:

```
rac-editions/editions/rac1-executive/build/iso/executive-edition.iso
```

If PCSX2 has that image open, `install.py` writes `executive-edition-2.iso`
(and so on) beside it instead. `install.py --economy classic` builds
retail's Challenge Mode economy.

**4. Play.** Open `executive-edition.iso` in PCSX2 like any disc (you need
your own PS2 BIOS), or burn it to a DVD for a real PS2.

## How the image is built

`install.py` takes a copy of your disc and changes it in place: the new
executable goes in new sectors at the end of the image, each level's code is
patched where it is, and each level's data is patched once (the Charge Boots,
Kalebo III's sign, the Randomizer's extra classes and the seed glyphs) and
written back in the sectors it had. The rest of the disc stays byte-for-byte
yours.

What a release ships (`tools/payload.py`) holds no bytes of either game. The
edition's code takes some tables from the discs (Going Commando's
animations, the title screen's button glyphs, two HUD palettes, the
Randomizer's item names); the payload has those cut out, with a note of how
to make each, and `install.py` makes them from your discs.

## Layout

This edition's folder (`editions/rac1-executive/`) in the rac-editions repository;
tools shared with the other editions are in the repository's `common/`.

```
src/        the edition's C, compiled with the game's compiler into a resident "mod segment"
tools/      the pipeline: release.py (build -> mod segment -> level-code patches -> payload),
            install.py (payload + your discs -> disc image), payload.py (what a release ships),
            overlay_patch.py (per-level patches), modseg.py (builds src/), splice_boots.py,
            gen_*.py (per-level data), gen_frontend.py (the title screen's programs),
            export-patches.sh (refreshes patches/)
patches/    what the edition adds to OpenRAC (two disc tools), as one diff
text/       the edition's new strings, in five languages
docs/       FEATURES.md (each feature and how it is patched), HQ_REPORT.md, DEBUGGING.md
```

## Rules

Same as OpenRAC's: your own disc is the evidence; no Sony SDK source,
samples or headers; no leaked material; never commit disc images,
executables, extracted data or build output.

## Thanks

The Randomizer's logic is based on Panda291's Ratchet & Clank world for
Archipelago.
