"""Load one level from the disc: its data sections, core assets and textures.

Ratchet & Clank's levels come through load_level (disc.py's table of contents); Going Commando's,
Up Your Arsenal's and Deadlocked's through load_wad_level (wads.py). Both give the same Level: the
core index and core data the four games share (games.py), the gameplay file, and the textures.
"""

from bisect import bisect_right
from dataclasses import dataclass, field
import struct

from disc import LEVEL_HEADER_SIZE, SECTOR, Disc
from formats import FormatError, Texture, overlay_sections, span, unpack, wad
import games

# The level data header: eleven (offset, size) pairs, names from Wrench's
# RacLevelDataHeader. The first feeds ParseBin through D_0015EF4C.
SECTION_NAMES = ("overlay", "sound_bank", "core_index", "gs_ram", "hud_header",
                 "hud_bank_0", "hud_bank_1", "hud_bank_2", "hud_bank_3",
                 "hud_bank_4", "core_data")
# Core index texture tables: (count, offset) pairs of 16-byte entries.
TEXTURE_TABLES = {"terrain": 0x30, "moby": 0x38, "tie": 0x40, "shrub": 0x48}
# Where the textures of the hero pack start among a level's "moby" ones: past any table's end.
HERO_TEXTURES = 1000
# Each of his looks past the first has this many places from there, its texture numbers.
HERO_LOOK_TEXTURES = 16
# Looks past what fits before ITEM_TEXTURES (Up Your Arsenal has 30: his armours and skins) take
# their places from here instead.
MORE_LOOK_TEXTURES = 2000


def hero_look_texture(number: int, i: int) -> int:
    """The texture number of texture I of his look NUMBER (1 up)."""
    at = HERO_TEXTURES + number * HERO_LOOK_TEXTURES
    return at + i if at + HERO_LOOK_TEXTURES <= ITEM_TEXTURES else MORE_LOOK_TEXTURES + number * HERO_LOOK_TEXTURES + i
# And those of the items he holds, one each, past all his looks'.
ITEM_TEXTURES = 1200
# The forms of his wrench, each a pack with one texture (the first of those places).
WRENCHES = 3
# The picture on his ship, past those.
SHIP_TEXTURE = 1300
# Clank's picture (Up Your Arsenal), his first skin; the others go out as clank_skin_NN.
CLANK_TEXTURE = 1310
# The pictures of the classes a level's scenes load (Up Your Arsenal), past all his looks'.
SCENE_TEXTURES = 3000
# What a moby class table entry's word +8 binds over all of the class's faces at load
# (games.Format.bound_textures; Up Your Arsenal's class loader, Veldin's func_L01_0042B4F8): 1 his ship's
# picture (the ship's parts 4308 to 4325 and hull 3412, as Going Commando's), 2 Clank's (601, 87).
BOUND_SHIP, BOUND_CLANK = 1, 2
# A hero pack's texture record: its width and height, CLUT and 8-bit pixels (func_00292078).
RECORD_SIZE, RECORD_CLUT, RECORD_PIXELS = 0x08, 0x20, 0x420
# Class tables: (count, offset) pairs; each entry starts with a core offset.
CLASS_TABLES = {"moby": (0x18, 32), "tie": (0x20, 32), "shrub": (0x28, 48)}


def decoded(raw: bytes) -> bytes:
    return wad(raw) if raw[:3] == b"WAD" else raw


@dataclass
class Level:
    id: int
    header: bytes
    stored: dict[str, bytes]      # Sections and ranges as they are on the disc.
    index: bytes                  # Core index, decoded.
    core: bytes                   # Core data, decoded.
    gameplay: bytes               # The gameplay copy the disc's version loads, decoded.
    overlay: dict
    textures: dict[tuple[str, int], Texture] = field(default_factory=dict)
    boundaries: list[int] = field(default_factory=list)
    version: str = "pal"          # The disc's version (disc.Version.key).
    game: str = "rac1"            # The game (games.FORMATS): which of the readers' per-game values apply.
    # The file the ties, shrubs and directional lights are read from when it is not the gameplay
    # file: Deadlocked keeps them in a file of their own (its art instances).
    art: bytes | None = None
    # What a later game's level could not decode and left out (games.Format.lenient), in words.
    problems: list[str] = field(default_factory=list)
    # A later game's streamed chunks past the core's (wads.chunk_ranges): (chunk, tfrag block,
    # collision block), each decoded, or None where the chunk has none.
    chunks: list[tuple[int, bytes | None, bytes | None]] = field(default_factory=list)
    # Going Commando's Ratchet: the file his class's packets are in (wads.WadDisc.hero_pack), which
    # the game loads over the class at run time. His textures are "moby" ones from HERO_TEXTURES.
    hero_mesh: bytes | None = None
    # The level's own program (its code overlay, decoded), for what a later game keeps there rather
    # than in its executable (Up Your Arsenal's normal table, lighting.program_normal_table).
    program: bytes = b""
    # His other looks, as (pack number, mesh file), and the wrench's mesh file in each of its forms.
    hero_looks: list[tuple[int, bytes]] = field(default_factory=list)
    wrench_meshes: list[bytes] = field(default_factory=list)
    # The items he holds, which the level's class table only names or leaves out: class number to
    # (decoded class, place among the textures from ITEM_TEXTURES).
    items: dict[int, tuple[bytes, int]] = field(default_factory=dict)
    # Going Commando: his ship's hulls, which the game loads over a class of its own in every level
    # and flight (func_002925F0), by the hull he has; the first is class 3412's.
    ship_bodies: list[bytes] = field(default_factory=list)
    # Going Commando: every paint job of his ship, 0 first (also ("moby", SHIP_TEXTURE)).
    ship_paints: list[Texture] = field(default_factory=list)
    # Going Commando's transition loader binds classes with a nonzero table word +8 to the paint.
    flight_ship_textures: bool = False
    # Up Your Arsenal: Clank's picture in each of his skins, 0 first (also ("moby", CLANK_TEXTURE)).
    clank_skins: list[Texture] = field(default_factory=list)
    # Up Your Arsenal: the moby classes its scenes load (scene_classes): class number to (class
    # blob, the texture numbers of its slots).
    scene_classes: dict[int, tuple[bytes, list[int]]] = field(default_factory=dict)
    # The sky's core block where the index cannot name it: Up Your Arsenal's loading screen keeps
    # its sky at the data base itself (offset 0, which the index's +0x10 reads as no sky).
    sky_at: int | None = None

    @property
    def instances(self) -> bytes:
        """The file the tie and shrub instances are in (art, or else the gameplay file)."""
        return self.gameplay if self.art is None else self.art

    def table(self, at: int, size: int) -> list[bytes]:
        count, offset = unpack("<II", self.index, at)
        data = span(self.index, offset, count * size)
        return [data[i * size:(i + 1) * size] for i in range(count)]

    def block(self, start: int) -> bytes:
        """A core block, ending at the next known block (Wrench's bounds)."""
        i = bisect_right(self.boundaries, start)
        if i == len(self.boundaries):
            raise FormatError(f"cannot bound core block at {start:#x}")
        return span(self.core, start, self.boundaries[i] - start)

    def texture(self, group: str, index: int) -> Texture:
        if (group, index) not in self.textures:
            raise FormatError(f"missing {group} texture {index}")
        return self.textures[(group, index)]


def load_level(disc: Disc, info: dict) -> Level:
    ranges = info["ranges"]
    data = disc.sectors(ranges["data"]["lba"], ranges["data"]["sectors"])
    stored, sections = {}, {}
    for i, name in enumerate(SECTION_NAMES):
        offset, size = unpack("<ii", data, i * 8)
        if size:
            stored[name] = span(data, offset, size)
            sections[name] = decoded(stored[name])
    for name in ("gameplay_ntsc", "gameplay_pal", "occlusion"):
        stored[name] = disc.sectors(ranges[name]["lba"], ranges[name]["sectors"])
    for name in ("overlay", "core_index", "core_data", "gs_ram"):
        if name not in sections:
            raise FormatError(f"level {info['id']} has no {name} section")
    index, core = sections["core_index"], sections["core_data"]
    if len(core) != unpack("<I", index, 0x8c)[0]:
        raise FormatError("core data size differs from its index")
    level = Level(info["id"], disc.read(info["header_lba"] * SECTOR, LEVEL_HEADER_SIZE), stored,
                  index, core, decoded(stored[disc.version.gameplay]), overlay_sections(sections["overlay"]))
    level.version = disc.version.key
    level.boundaries = core_boundaries(level)
    level.textures = textures(level, sections["gs_ram"])
    return level


def core_boundaries(level: Level) -> list[int]:
    """Where each core block starts (Wrench's enumerate_level_core_block_boundaries): a block ends
    where the next one starts."""
    fmt = games.of(level)
    words = [unpack("<I", level.index, at)[0] for at in (0x08, 0x0c, 0x10, 0x14, 0x60)]
    bounds = {len(level.core), *words}
    for at, size in CLASS_TABLES.values():
        bounds.update(unpack("<I", entry)[0] for entry in level.table(at, size))
    sequences, = unpack("<I", level.index, 0x78)
    if sequences and fmt.ratchet_sequences:  # 256 ratchet sequence offsets, stored in the index.
        bounds.update(o for o in unpack("<256i", level.index, sequences) if o > 0)
    if fmt.gadgets:
        bounds.update(unpack("<I", entry)[0] for entry in level.table(0x80, 16))  # Gadgets.
    if fmt.moby_sound_remap:
        bounds.add(unpack("<I", level.index, 0xb4)[0])
    return sorted(b for b in bounds if 0 < b <= len(level.core))


def textures(level: Level, gs: bytes) -> dict[tuple[str, int], Texture]:
    """Base mip levels of every texture, checked against the GS RAM table.

    An entry is (pixel offset from the texture base, width, height, type,
    palette in 256-byte units, mips, pad). Palettes must be RGBA32 CLUTs
    (PSM 0) that the level's GS RAM table uploads.
    """
    fmt = games.of(level)
    base, = unpack("<I", level.index, 0x60)
    gs_table, stashed, stash = level.table(0x00, 16), set(), 0
    if fmt.stash:
        # From Going Commando on, the GS RAM table goes on past its count with one entry per
        # permanently stashed moby texture block (index +0x84 of them): the textures of the moby
        # classes listed at +0xac (s16, ending at a negative one) keep their pixels in the GS RAM
        # lump, from the first such entry's address (Wrench's unpack_level_core).
        extra, = unpack("<i", level.index, 0x84)
        count, offset = unpack("<II", level.index, 0x00)
        gs_table = [span(level.index, offset + i * 16, 16) for i in range(count + max(extra, 0))]
        if extra > 0:
            stash = stash_at(level.index)
            classes, at = set(), unpack("<I", level.index, 0xac)[0]
            while (class_id := unpack("<h", level.index, at)[0]) >= 0:
                classes.add(class_id)
                at += 2
            for entry in level.table(0x18, 32):
                if unpack("<i", entry, 4)[0] in classes:
                    stashed.update(slot for slot in entry[16:32] if slot != 0xff)
    clut32 = {unpack("<I", e, 8)[0] for e in gs_table if unpack("<I", e)[0] == 0}
    result = {}
    for group, at in TEXTURE_TABLES.items():
        for i, entry in enumerate(level.table(at, 16)):
            pixels, width, height, _kind, palette, _mips, _pad = unpack("<I6H", entry)
            if not width and not height:
                continue
            if palette * 256 not in clut32:
                raise FormatError(f"{group} texture {i} uses an unknown palette")
            if group == "moby" and i in stashed:
                data = span(gs, stash + pixels, width * height)
            else:
                data = span(level.core, base + pixels, width * height)
            if fmt.swizzled_textures:
                data = unswizzle(data, width)
            result[(group, i)] = Texture(width, height, data, span(gs, palette * 256, 1024))
    # Ratchet & Clank's shrub billboards: a shrub class entry's last 16 bytes are its billboard's
    # width, height, mip count and the GS RAM blocks (256 bytes each) of its CLUT and pixels, keyed
    # ("billboard", class id). A class without a billboard has no size.
    if fmt.game == "rac1":
        for entry in level.table(0x28, 48):
            class_id, = unpack("<I", entry, 4)
            width, height, _levels, palette, pixels = unpack("<5h", entry, 32)
            if (width > 0 and height > 0 and palette >= 0 and pixels >= 0
                    and pixels * 256 + width * height <= len(gs) and palette * 256 + 1024 <= len(gs)):
                result[("billboard", class_id)] = Texture(width, height, span(gs, pixels * 256, width * height),
                                                          span(gs, palette * 256, 1024))
    result.update(metal_maps(fmt, level.index, gs, stash))
    return result


# The chrome (128 x 128) and glass (64 x 64) maps the metal packets are drawn with: byte offsets
# into the GS RAM lump of their PSMT8 pixels and CLUT, at core index 0x90 / 0x94 and 0x98 / 0x9C
# (ReRAC moby_skinning_lighting.md 9, "Texture"). Blurry environment pictures, alpha 13..0x80.
# Going Commando's pixels are the first two pictures of the stash, offsets 0 and 0x4000 in
# every level (the stashed moby textures follow from 0x5000): the GS RAM table's first entry
# past its count is a 128 x 128 picture at stash offset 0, the next a 64 x 64 one at 0x4000.
# The game sends them to GS block 0xB00 and 0xC00 (PSMT8H, seen in level 0's and level 1's GS
# memory, byte for byte the lump from the stash's address). Offset 0 of the texture data is
# the first terrain texture, another picture. The CLUTs are the lump's first two, at 0 and 0x400.
METAL_MAPS = ((("metal", -2), 0x90, 128), (("metal", -3), 0x98, 64))


def metal_maps(fmt, index: bytes, gs: bytes, stash: int) -> dict[tuple[str, int], Texture]:
    """The chrome and glass maps a level's core index places in its GS RAM lump GS, keyed
    ("metal", -2) and ("metal", -3); STASH is where the lump's stashed textures start."""
    result = {}
    for key, at, size in METAL_MAPS:
        pixels, palette = unpack("<II", index, at)
        if fmt.maps_in_textures:
            if stash and stash + pixels + size * size <= len(gs) and palette + 1024 <= len(gs):
                result[key] = Texture(size, size, span(gs, stash + pixels, size * size),
                                      span(gs, palette, 1024))
        elif pixels and pixels + size * size <= len(gs) and palette + 1024 <= len(gs):
            result[key] = Texture(size, size, span(gs, pixels, size * size), span(gs, palette, 1024))
    return result


def stash_at(index: bytes) -> int:
    """Where a core index's stashed moby texture blocks start in its GS RAM lump (Going Commando
    on, textures()): the address of the GS RAM table's first entry past its count, or 0 when the
    level stashes none (index +0x84)."""
    extra, = unpack("<i", index, 0x84)
    count, offset = unpack("<II", index, 0x00)
    return unpack("<i", index, offset + count * 16 + 8)[0] if extra > 0 else 0


def record_texture(data: bytes, at: int) -> Texture:
    """The texture record at AT."""
    width, height = unpack("<2i", data, at + RECORD_SIZE)
    return Texture(width, height, span(data, at + RECORD_PIXELS, width * height), span(data, at + RECORD_CLUT, 1024))


def hero_textures(data: bytes) -> list[Texture]:
    """A hero pack's textures: a count, then the offset of each record."""
    count, = unpack("<i", data)
    return [record_texture(data, at) for at in unpack(f"<{count}i", data, 4)]


def unswizzle(pixels: bytes, width: int, inverse: bool = False) -> bytes:
    """Deadlocked's 8-bit textures in row order. They are stored as the GS lays a PSMT8 texture
    out in its memory: each 32-byte run of a pair of rows holds blocks of four columns by four
    rows, every other run turned by one byte. The mapping is Wrench's map_pixel_index_rac4
    (src/core/texture.cpp, GPL-3.0-or-later), written out again: stored byte i is pixel (x, y).
    INVERSE: pixel i is stored byte (x, y), the inverse permutation used to swizzle rows."""
    out = bytearray(len(pixels))
    for i, value in enumerate(pixels):
        pair = i // (width * 2)
        row = pair * 2 if pair % 2 == 0 else (pair - 1) * 2 + 1
        column_block = (i % (width * 2)) // 32
        lane, quad, odd = i % 4, (i // 4) % 4, i % 2
        turn = (i // 16) % 2
        if (pair // 2) % 2:
            turn = 1 - turn
        lane = (lane + turn) % 4 if odd == 0 else (lane - turn + 4) % 4
        x = quad + (lane + column_block * 4) * 4
        y = row + odd * 2
        at = min(x % width + y * width, len(pixels) - 1)
        if inverse:
            out[i] = pixels[at]
        else:
            out[at] = value
    return bytes(out)


def wad_level_data(source, entry: dict) -> dict[str, bytes]:
    """A later game's level's data sections (wads.DATA_SECTIONS: the code overlay, core index, GS
    RAM lump, core data...) by name, as stored: one of a wads.WadDisc's levels()."""
    import wads  # here: wads imports disc, as this module does, and nothing else needs it

    part = entry["level"]
    ranges = wads.level_ranges(part["header"], source.version)
    data = source.disc.sectors(part["lba"] + ranges["data"]["sector"], ranges["data"]["sectors"])
    stored = {}
    for i, name in enumerate(wads.DATA_SECTIONS[len(part["header"])]):
        offset, size = unpack("<ii", data, i * 8)
        if size > 0:
            stored[name] = span(data, offset, size)
    return stored


def load_wad_level(source, entry: dict) -> Level:
    """A Going Commando, Up Your Arsenal or Deadlocked level (one of a wads.WadDisc's levels()):
    its level data (the code overlay, core index, GS RAM lump and core data), its gameplay file
    and, in Deadlocked, its art instances, decoded into the Level the readers take."""
    import wads  # here: wads imports disc, as this module does, and nothing else needs it

    version = source.version
    part = entry["level"]
    ranges = wads.level_ranges(part["header"], version)
    disc = source.disc
    stored = wad_level_data(source, entry)
    sections = {name: decoded(raw) for name, raw in stored.items()}
    for name in ("core_index", "core_data", "gs_ram"):
        if name not in sections:
            raise FormatError(f"{version.game} level {entry['id']} has no {name} section")
    if "gameplay_core" in sections:  # Deadlocked: the level data holds both instance files
        gameplay, art = sections["gameplay_core"], sections.get("art_instances")
    else:
        g = ranges["gameplay"]
        stored["gameplay"] = disc.sectors(part["lba"] + g["sector"], g["sectors"])
        gameplay, art = decoded(stored["gameplay"]), None
    try:
        overlay = overlay_sections(sections["overlay"]) if "overlay" in sections else None
    except FormatError:
        overlay = None
    index, core = sections["core_index"], sections["core_data"]
    if len(core) != unpack("<I", index, 0x8c)[0]:
        raise FormatError("core data size differs from its index")
    level = Level(entry["id"], part["header"], stored, index, core, gameplay,
                  overlay or {"entry_point": 0, "sections": []})
    level.game, level.version, level.art = version.game, version.key, art
    level.program = sections.get("overlay", b"")
    for chunk, sector, count in wads.chunk_ranges(part["header"]):
        if chunk == 0:
            continue  # chunk 0 is the core's own terrain and collision (Wrench reads it from the core)
        data = disc.sectors(part["lba"] + sector, count)
        tfrags, collision = unpack("<ii", data)
        level.chunks.append((chunk, decoded(data[tfrags:]) if tfrags > 0 else None,
                             decoded(data[collision:]) if collision > 0 else None))
    level.boundaries = core_boundaries(level)
    level.textures = textures(level, sections["gs_ram"])
    if version.hero_packs:
        hero_files(level, source)
    if version.scene_classes:
        scene_classes(level, source.scene_class_lumps(entry))
    return level


# A scene class lump's picture: a PIF ("2FIP", +8 its width, +0xC its height, +0x10 its format,
# 0x13 PSMT8), its CLUT at +0x20 and its pixels at +0x420; the spaceships' too (spaceships.py).
PIF_SIZE, PIF_CLUT, PIF_PIXELS = 0x08, 0x20, 0x420


def scene_classes(level: Level, lumps: list[bytes]) -> None:
    """Up Your Arsenal's scenes play with moby classes of their own, which the scene loads into
    free class slots while it plays (Veldin's first: Clank as class 10, slot 153, and the gun the
    Ranger hands over, 7322, slot 154). Each lump (wads.WadDisc.scene_class_lumps) opens with
    16-byte entries up to a word -1: the class number, the offset of its pictures (0 for none),
    the offset of its blob, 0. The pictures are a count and each one's offset from there (PIF).
    A class without pictures is Clank's, class 10 in every scene: its GS blocks were seen holding
    his picture's TEX0 (0x001D4BA8), as class 601's do. Each class is taken once, from the first
    scene that loads it, and only where the level has no class of that number of its own."""
    own = {unpack("<i", entry, 4)[0] for entry in level.table(0x18, 32)}
    place = SCENE_TEXTURES
    for raw in lumps:
        try:
            lump = decoded(raw)
        except FormatError as exc:
            level.problems.append(f"scene classes: not unpacked ({exc})")
            continue
        entries = []
        for at in range(0, len(lump) - 15, 16):
            class_id, pictures, start, pad = unpack("<4i", lump, at)
            if class_id == -1:
                break
            if pad or not 0 < start < len(lump) or not 0 <= pictures < len(lump):
                entries = []
                level.problems.append(f"scene classes: entry {at // 16} out of the lump")
                break
            entries.append((class_id, pictures, start))
        bounds = sorted({len(lump)} | {start for _, _, start in entries}
                        | {pictures for _, pictures, _ in entries if pictures})
        for class_id, pictures, start in entries:
            if class_id in own or class_id in level.scene_classes:
                continue
            blob = lump[start:bounds[bounds.index(start) + 1]]
            if not pictures:
                if ("moby", CLANK_TEXTURE) not in level.textures:
                    continue
                level.scene_classes[class_id] = (blob, [CLANK_TEXTURE] * 16)
                continue
            count, = unpack("<i", lump, pictures)
            keys = []
            for offset in unpack(f"<{count}i", lump, pictures + 4) if 0 < count <= 16 else ():
                pif = pictures + offset
                width, height, fmt = unpack("<3i", lump, pif + PIF_SIZE)
                if lump[pif:pif + 4] != b"2FIP" or fmt != 0x13:
                    break
                level.textures[("moby", place)] = Texture(width, height,
                                                          span(lump, pif + PIF_PIXELS, width * height),
                                                          span(lump, pif + PIF_CLUT, 1024))
                keys.append(place)
                place += 1
            if not keys:
                level.problems.append(f"scene class {class_id}: pictures not read")
                continue
            level.scene_classes[class_id] = (blob, keys + [keys[-1]] * (16 - len(keys)))


# The title world: the space flight behind the title and the main menu (the boot program's
# transition_load_wad). Its lump (global table 0x14e8) is a level core whose header lists the same
# tables in another order; as ReRAC's TitleWorld (crates/rc-formats/src/frontend.rs; ISC License,
# Copyright (c) 2026 ReRAC contributors) a level core index is rebuilt over it, so the level readers
# read it unchanged. Exported as level 99.
TITLE_ID = 99
TITLE_INDEX_TABLES = 0x100


def load_title(disc: Disc, survey: dict) -> Level:
    ref = next(r for r in survey["global_references"] if r["group"] == "unknown_wad")
    lump = decoded(disc.sectors(ref["lba"], (ref["bytes"] + SECTOR - 1) // SECTOR))

    def h(i: int) -> int:
        return unpack("<i", lump, i * 4)[0]

    base, p = h(1), TITLE_INDEX_TABLES
    if not 0 < base <= len(lump):
        raise FormatError(f"title world: data base {base:#x}")
    header = bytearray(TITLE_INDEX_TABLES)

    def put(at: int, value: int) -> None:
        struct.pack_into("<i", header, at, value)

    def table(at: int, count: int, offset: int) -> None:
        put(at, h(count))
        put(at + 4, h(offset) + p)

    table(0x00, 2, 3)          # the GS upload
    put(0x08, h(4))            # tfrags
    put(0x10, h(5))            # sky
    table(0x18, 6, 7)          # moby classes
    table(0x20, 8, 9)          # tie classes
    table(0x28, 0xa, 0xb)      # shrub classes
    table(0x30, 0xc, 0xd)      # tfrag textures
    table(0x38, 0xe, 0xf)      # moby textures
    table(0x40, 0x10, 0x11)    # tie textures
    table(0x48, 0x12, 0x13)    # shrub textures
    table(0x50, 0x14, 0x15)    # particle textures
    table(0x58, 0x16, 0x17)    # effect textures
    put(0x60, h(0x18))         # texture data
    put(0x64, h(0x19))         # particle bank
    put(0x68, h(0x1a))         # effect bank
    put(0x6c, h(0x1b) + p)     # particle definitions
    put(0x90, h(0x1c))         # chrome map texture
    put(0x94, h(0x1d))         # chrome map palette
    data = lump[base:]
    put(0x8c, len(data))
    index = bytes(header) + lump[:base]
    gameplay = data[h(0x1f):]
    level = Level(TITLE_ID, b"", {}, index, data, gameplay, {"entry_point": 0, "sections": []})
    level.version = disc.version.key
    level.boundaries = core_boundaries(level)
    level.textures = textures(level, lump[h(0):base])
    return level


# The flight between planets: the transition lump (global table 0x13b8) that the levels'
# EnterSpaceLoadingLoop loads. As ReRAC reads it (crates/rc-formats/src/transition.rs; ISC License,
# Copyright (c) 2026 ReRAC contributors), header word 1 is the data base and word 0x12 the sky
# block (six shells with their own textures), which LoadSky makes the flight's sky. Exported as
# level 98 with that sky and the lump's moby classes (the ships, words 4 and 5, with their textures:
# words 6, 7 and 0xc); the planet picture and the caption are the game's draws.
FLIGHT_ID = 98


def load_flight(disc: Disc, survey: dict) -> Level:
    ref = next(r for r in survey["global_references"] if r["group"] == "transition")
    lump = decoded(disc.sectors(ref["lba"], (ref["bytes"] + SECTOR - 1) // SECTOR))
    return flight_level(lump, FLIGHT_ID, disc.version.key)


def hero_looks(level: Level, source) -> None:
    """Ratchet's packs: his first look over class 0 and each other look (his armours) as a class of
    its own, for the port to draw the one the game loaded."""
    level.hero_mesh, pack = source.hero_pack()
    for i, texture in enumerate(hero_textures(pack)):
        level.textures[("moby", HERO_TEXTURES + i)] = texture
    for number in range(1, source.version.hero_armours):
        mesh, pack = source.hero_pack(number)
        level.hero_looks.append((number, mesh))
        for i, texture in enumerate(hero_textures(pack)):
            level.textures[("moby", hero_look_texture(number, i))] = texture


def hero_files(level: Level, source) -> None:
    """What a later game loads over Ratchet's class and his hand at run time: his packs, the wrench's
    (the next packs, func_00292408) and the banks of what he holds."""
    hero_looks(level, source)
    place = 0
    armours = source.version.hero_armours
    for pack_number in source.version.wrench_packs or range(armours, armours + WRENCHES):
        mesh, pack = source.hero_pack(pack_number)
        level.wrench_meshes.append(mesh)
        level.textures[("moby", ITEM_TEXTURES + place)] = hero_textures(pack)[0]
        place += 1
    for class_id, item, texture in source.item_banks():
        level.items[class_id] = (decoded(item), place)
        level.textures[("moby", ITEM_TEXTURES + place)] = hero_textures(decoded(texture))[0]
        place += 1
    level.ship_paints = [record_texture(raw, 0) for raw in source.ship_textures()]
    level.textures[("moby", SHIP_TEXTURE)] = level.ship_paints[0]
    level.ship_bodies = source.ship_bodies()
    level.clank_skins = [record_texture(raw, 0) for raw in source.clank_textures()]
    if level.clank_skins:
        level.textures[("moby", CLANK_TEXTURE)] = level.clank_skins[0]


# Up Your Arsenal's loading screen between levels, the ship's scene (wads.Version.loading_ship_pack):
# its pack is a small core of its own. Its header's words as the boot program reads them (0x003C10B0,
# the mobys' class data at the data base plus a class entry's offset, seen in the loading screen's
# memory): 1 the GS RAM lump, 2 the data base, 4 and 5 the GS upload table, 0xa and 0xc the moby
# classes (Ratchet, Clank, the ship's parts 4308 to 4325, the planet 7683), 0xe and 0xf the moby
# textures, 0x17 the texture data. Word 0 holds the parts the scene has (0x003BBDC0's flags,
# 0x001D8CD4): with bit 0, word 9 is its sky, from the data base, which LoadSky (0x00398A48) makes
# the boot program's: three shells, the stars and the galaxy, turned by SkyDraw (0x003CE568) each
# pass. Exported as level 97 with those classes, that sky and Ratchet's pack, for the window to draw
# the loading screen's sky and mobys with (rac3-pal/profile.cpp); the caption is the game's draw.
LOADING_ID = 97


def load_wad_loading(source) -> Level:
    lump = decoded(source.loading_pack(source.version.loading_ship_pack))

    def h(i: int) -> int:
        return unpack("<i", lump, i * 4)[0]

    gs_at, base, p = h(1), h(2), TITLE_INDEX_TABLES
    if not 0 < gs_at < base <= len(lump):
        raise FormatError(f"loading screen: GS RAM {gs_at:#x}, data base {base:#x}")
    header = bytearray(TITLE_INDEX_TABLES)

    def put(at: int, value: int) -> None:
        struct.pack_into("<i", header, at, value)

    def table(at: int, count: int, offset: int) -> None:
        put(at, h(count))
        put(at + 4, h(offset) + p)

    table(0x00, 4, 5)          # the GS upload
    put(0x0c, 0)
    table(0x18, 0xa, 0xc)      # moby classes
    table(0x38, 0xe, 0xf)      # moby textures
    put(0x60, h(0x17))         # texture data
    data = lump[base:]
    put(0x8c, len(data))
    index = bytes(header) + lump[:base]
    level = Level(LOADING_ID, b"", {}, index, data, bytes(0x100), {"entry_point": 0, "sections": []})
    level.game, level.version = source.version.game, source.version.key
    level.boundaries = core_boundaries(level)
    gs = lump[gs_at:base]
    level.textures = textures(level, gs)
    # The maps the metal packets are drawn with (Ratchet's armour, Clank, the ship's trim and
    # canopy). The chrome map is the pack's own: 0x003BBDC0 makes the packets' TEX0 from words 0x15
    # and 0x16, its pixels' and CLUT's offsets in the GS RAM lump (the levels' chrome map, byte for
    # byte). The pack has no glass map: that TEX0 (0x001D9F78) stays as the level before left it,
    # and every level's is one picture, read here from the first level's lump.
    chrome, palette = h(0x15), h(0x16)
    if 0 <= chrome <= len(gs) - 128 * 128 and 0 <= palette <= len(gs) - 1024:
        level.textures[("metal", -2)] = Texture(128, 128, span(gs, chrome, 128 * 128), span(gs, palette, 1024))
    level.textures.update((key, texture) for key, texture in first_level_maps(source).items()
                          if key not in level.textures)
    level.no_terrain = True
    if h(0) & 1:
        level.sky_at = h(9)
    if source.version.hero_packs:
        hero_files(level, source)
    return level


def first_level_maps(source) -> dict[tuple[str, int], Texture]:
    """The chrome and glass maps (metal_maps) of the first level on a later game's disc, from its
    core index and GS RAM lump alone; none if it has no level."""
    entry = next((e for e in source.levels() if "level" in e), None)
    if entry is None:
        return {}
    stored = wad_level_data(source, entry)
    if "core_index" not in stored or "gs_ram" not in stored:
        return {}
    index = decoded(stored["core_index"])
    return metal_maps(games.FORMATS[source.version.game], index, decoded(stored["gs_ram"]), stash_at(index))


def load_wad_flight(source, number: int) -> Level:
    """Going Commando's flights to a planet: the same lump, four of them (wads.WadDisc.flight), which
    its transition loader (func_002EAB18) reads as Ratchet & Clank's does. Levels 98 down to 95."""
    level = flight_level(decoded(source.flight(number)), FLIGHT_ID - number, source.version.key)
    level.game = source.version.game
    level.flight_ship_textures = True
    # He sits in the cockpit in his armour (the Behind the Hero scenes play here).
    hero_looks(level, source)
    level.ship_paints = [record_texture(raw, 0) for raw in source.ship_textures()]
    level.textures[("moby", SHIP_TEXTURE)] = level.ship_paints[0]
    level.ship_bodies = source.ship_bodies()
    return level


def flight_level(lump: bytes, number: int, version: str) -> Level:
    def h(i: int) -> int:
        return unpack("<i", lump, i * 4)[0]

    base, sky_at, p = h(1), h(0x12), TITLE_INDEX_TABLES
    if not 0 < base <= len(lump) or not 0 < sky_at < len(lump) - base:
        raise FormatError(f"flight: data base {base:#x}, sky {sky_at:#x}")
    header = bytearray(TITLE_INDEX_TABLES)

    def put(at: int, value: int) -> None:
        struct.pack_into("<i", header, at, value)

    def table(at: int, count: int, offset: int) -> None:
        put(at, h(count))
        put(at + 4, h(offset) + p)

    table(0x00, 2, 3)          # the GS upload
    put(0x10, sky_at)          # sky
    table(0x18, 4, 5)          # moby classes: the ships (531, 532, 533)
    table(0x38, 6, 7)          # moby textures
    put(0x60, h(0xc))          # texture data
    put(0x90, h(0x10))         # chrome map texture
    put(0x94, h(0x11))         # chrome map palette
    data = lump[base:]
    put(0x8c, len(data))
    index = bytes(header) + lump[:base]
    level = Level(number, b"", {}, index, data, bytes(0x100), {"entry_point": 0, "sections": []})
    level.version = version
    level.boundaries = core_boundaries(level)
    level.textures = textures(level, lump[h(0):base])
    level.no_terrain = True
    return level

