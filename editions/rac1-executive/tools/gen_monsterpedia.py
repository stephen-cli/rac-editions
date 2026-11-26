#!/usr/bin/env python3
"""
The Monsterpedia's data (src/monsterpedia.c): the disc file with every entry's text, bars and picture, and the
tables the resident segment needs to count kills and read the file.

Reads text/monsterpedia.tsv, a row per entry in the order the page shows them:

  slot      the entry's kill count in the save (0-125). An entry keeps its slot for good: saves hold the counts
            by slot, so a slot is never reused or renumbered.
  name      "Horny Toad"
  classes   the moby classes whose deaths count for it, separated by commas (Going Commando's table allows four)
  size      "Small", "Medium", "Large": shown as written
  planet    the home planet, shown as written
  health, armor, toughness    the three bars, 0-100
  picture   the picture's file in art/monsterpedia/, a PNG with a transparent background; a missing file gets a
            placeholder card, and the tool says so
  text      the description

Writes build/monsterpedia/monsterpedia.bin, the file the installer puts on the disc:

  the index, from sector 0: {u32 "MPD1", u16 entries, u16 picture side in pixels}, a 16-byte record per entry
  {u8 slot, u8 bars[3], u16 name, u16 size, u16 planet, u16 text, u16 picture sector, u16 0}, then the strings
  (zero-terminated; the u16s are offsets from the index's start, the picture's sector counts from the file's)
  a picture per entry, each from a sector boundary: a texture file as the game's load_texture_file reads the
  menus' streamed images: 0x20 bytes of header with the width and height at +8 and +0xC, 256 RGBA colours in
  the GS's CSM1 order (alpha 0x80 opaque), then PICTURE_SIDE x PICTURE_SIDE 8-bit pixels
  the picture the Help page shows beside the Monsterpedia's row (art/monsterpedia/help_row.png), in the same
  form: it fills the texture's top left 147 x 133, the part that page's picture box draws, cut to the box's
  proportions

and build/modseg/gen_monsterpedia.c: ee_monsterpedia_classes ({class, slot} per counted class, ended by
0xFFFF), the index's and a picture's length in sectors and the row picture's first sector.

A picture loses its transparent border and is fitted whole into the picture box's inside, its proportions kept
and centred (space is left at the sides of a tall one, above and below a wide one). The box's inside is not
square and the menu's pixels are not either, so the fitted picture is stored stretched over the square texture,
which the page draws over the whole inside. It is reduced to 256 colours chosen where the picture's colours
vary most (reduced()).

  python tools/gen_monsterpedia.py
"""
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
SECTOR = 2048
MAGIC = b"MPD1"
PICTURE_SIDE = 256
# The picture box's inside as the screen shows it, width over height: the box is 258 x 237 of the menu's 512 x 448
# pixels (BOX_PLACE in src/monsterpedia.c), PICTURE_MARGIN of 14 is kept clear on each side, and a menu pixel is
# 7/6 as wide as it is tall on the screen (512 x 448 fills a 4:3 picture).
PICTURE_ASPECT = ((258 - 2 * 14) * 7 / 6) / (237 - 2 * 14)
# The picture the Help page shows beside the Monsterpedia's row, and the part of a texture its picture box draws
# over the whole box (the Help pictures' size in the game: the box's record, D_001CFCA0).
ROW_PICTURE = "help_row.png"
ROW_PICTURE_SIZE = (147, 133)
COLOURS = 256
SLOTS = 126                     # EE_KILLS_SLOTS in src/modseg.h
MOST_CLASSES = 4
COLUMNS = ["slot", "name", "classes", "size", "planet", "health", "armor", "toughness", "picture", "text"]
RECORD = struct.Struct("<4B5HH")
HEADER = struct.Struct("<4sHH")


def padded(blob: bytes) -> bytes:
    return blob.ljust(-(-len(blob) // SECTOR) * SECTOR, b"\0")


def read_entries(path: Path) -> list[dict]:
    entries = []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        cells = line.split("\t")
        if len(cells) != len(COLUMNS):
            raise SystemExit(f"{path.name}:{number}: {len(cells)} columns, expected {len(COLUMNS)}")
        entry = dict(zip(COLUMNS, cells))
        entry["slot"] = int(entry["slot"])
        entry["classes"] = [int(c) for c in entry["classes"].split(",")]
        entry["bars"] = [int(entry[bar]) for bar in ("health", "armor", "toughness")]
        if not 0 <= entry["slot"] < SLOTS:
            raise SystemExit(f"{path.name}:{number}: slot {entry['slot']} is outside 0-{SLOTS - 1}")
        if not 1 <= len(entry["classes"]) <= MOST_CLASSES:
            raise SystemExit(f"{path.name}:{number}: an entry counts one to {MOST_CLASSES} classes")
        if any(not 0 <= bar <= 100 for bar in entry["bars"]):
            raise SystemExit(f"{path.name}:{number}: a bar is outside 0-100")
        for field in ("name", "size", "planet", "text"):
            try:
                entry[field].encode("ascii")
            except UnicodeEncodeError:
                raise SystemExit(f"{path.name}:{number}: {field} has a character the game's font lacks") from None
        entries.append(entry)
    slots = [e["slot"] for e in entries]
    classes = [c for e in entries for c in e["classes"]]
    if len(set(slots)) != len(slots):
        raise SystemExit(f"{path.name}: two entries share a slot")
    if len(set(classes)) != len(classes):
        raise SystemExit(f"{path.name}: a class counts for two entries")
    return entries


# --- pictures -------------------------------------------------------------------------------------------------

def png_rgba(data: bytes) -> tuple[int, int, list[tuple[int, int, int, int]]]:
    """A non-interlaced 8-bit RGB or RGBA PNG as (width, height, [(r, g, b, a)])."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit("not a PNG")
    pos, idat = 8, b""
    while pos < len(data):
        length, kind = struct.unpack_from(">I4s", data, pos)
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, colour_type, _, _, interlace = struct.unpack(">2I5B", body)
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    if depth != 8 or interlace or colour_type not in (2, 6):
        raise SystemExit("only 8-bit, non-interlaced RGB and RGBA PNGs are supported")
    bpp = 4 if colour_type == 6 else 3
    raw = zlib.decompress(idat)
    stride = width * bpp
    pixels = []
    previous = bytearray(stride)
    for y in range(height):
        kind = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if kind == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 0xFF
        elif kind == 2:
            for i in range(stride):
                line[i] = (line[i] + previous[i]) & 0xFF
        elif kind == 3:
            for i in range(stride):
                left = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + (left + previous[i]) // 2) & 0xFF
        elif kind == 4:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                b = previous[i]
                c = previous[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        for x in range(0, stride, bpp):
            pixels.append((line[x], line[x + 1], line[x + 2], line[x + 3] if bpp == 4 else 255))
        previous = line
    return width, height, pixels


def trimmed(width: int, height: int, pixels: list) -> tuple[int, int, list]:
    """The picture without its fully transparent border, so the fit is to what the picture shows."""
    rows = [y for y in range(height) if any(p[3] for p in pixels[y * width:(y + 1) * width])]
    if not rows:
        return width, height, pixels
    top, bottom = rows[0], rows[-1] + 1
    columns = [x for x in range(width) if any(pixels[y * width + x][3] for y in range(top, bottom))]
    left, right = columns[0], columns[-1] + 1
    kept = [p for y in range(top, bottom) for p in pixels[y * width + left:y * width + right]]
    return right - left, bottom - top, kept


def fit(width: int, height: int, pixels: list, side: int, aspect: float) -> list[tuple[int, int, int, int]]:
    """The picture fitted whole into a frame ASPECT times as wide as it is tall, centred on transparency, with
    the frame stretched over a SIDE x SIDE square. Each output pixel averages the source pixels it covers,
    colours weighted by alpha so a transparent edge does not darken the outline."""
    shape = width / height / aspect         # over 1: the picture is wider than the frame
    out_w = max(1, round(side * min(1.0, shape)))
    out_h = max(1, round(side * min(1.0, 1 / shape)))
    scale_x, scale_y = width / out_w, height / out_h
    left = (side - out_w) // 2
    top = (side - out_h) // 2
    out = [(0, 0, 0, 0)] * (side * side)
    for y in range(out_h):
        y0 = min(height - 1, int(y * scale_y))
        y1 = max(y0 + 1, min(height, int((y + 1) * scale_y)))
        for x in range(out_w):
            x0 = min(width - 1, int(x * scale_x))
            x1 = max(x0 + 1, min(width, int((x + 1) * scale_x)))
            r = g = b = a = 0
            for sy in range(y0, y1):
                row = sy * width
                for sx in range(x0, x1):
                    pr, pg, pb, pa = pixels[row + sx]
                    r += pr * pa
                    g += pg * pa
                    b += pb * pa
                    a += pa
            count = (y1 - y0) * (x1 - x0)
            if a:
                out[(top + y) * side + left + x] = (r // a, g // a, b // a, a // count)
    return out


def cover(width: int, height: int, pixels: list, side: int, size: tuple[int, int]) -> list:
    """The picture filling the top left SIZE of a SIDE x SIDE square, which the screen shows 7/6 as wide as its
    pixels count: cut evenly at the two edges that do not fit, and its last column and row repeated once beyond
    SIZE so the texture's filtering finds the picture's own colours there."""
    out_w, out_h = size
    shape = width / height / (out_w * 7 / 6 / out_h)    # over 1: the picture is wider than the box
    kept_w = min(width, round(width / shape)) if shape > 1 else width
    kept_h = min(height, round(height * shape)) if shape < 1 else height
    left, top = (width - kept_w) // 2, (height - kept_h) // 2
    out = [(0, 0, 0, 0)] * (side * side)
    for y in range(min(side, out_h + 1)):
        fy = min(y, out_h - 1)
        y0 = top + fy * kept_h // out_h
        y1 = max(y0 + 1, top + (fy + 1) * kept_h // out_h)
        for x in range(min(side, out_w + 1)):
            fx = min(x, out_w - 1)
            x0 = left + fx * kept_w // out_w
            x1 = max(x0 + 1, left + (fx + 1) * kept_w // out_w)
            block = [pixels[sy * width + sx] for sy in range(y0, y1) for sx in range(x0, x1)]
            out[y * side + x] = tuple(sum(p[ch] for p in block) // len(block) for ch in range(3)) + (255,)
    return out


def premultiplied(colour: tuple) -> tuple:
    """COLOUR with its red, green and blue scaled by its alpha: the weight each has on the screen."""
    r, g, b, a = colour
    return (r * a // 255, g * a // 255, b * a // 255, a)


def spread(box: list, counts: dict) -> tuple[float, int, float]:
    """How far BOX's colours lie from their mean on the channel where that is greatest, summed over the pixels
    that have them: (the sum of squares, the channel, the mean)."""
    weight = sum(counts[c] for c in box)
    widest = (0.0, 0, 0.0)
    for channel in range(4):
        mean = sum(c[channel] * counts[c] for c in box) / weight
        squares = sum((c[channel] - mean) ** 2 * counts[c] for c in box)
        if squares > widest[0]:
            widest = (squares, channel, mean)
    return widest


def reduced(pixels: list, colours: int) -> tuple[list, list[int]]:
    """PIXELS reduced to at most COLOURS: the palette and each pixel's index. Entry 0 is transparent black and
    takes every fully transparent pixel. The rest come from splitting, until there are enough, the group of
    colours with the greatest spread() at its mean on that channel, so the palette goes where most pixels differ
    most: a smooth surface keeps its shades and a few stray colours do not take entries from it. Colours are
    compared premultiplied, which keeps a picture's faint edge from counting as a range of colours."""
    counts: dict[tuple, int] = {}
    for p in pixels:
        if p[3]:
            colour = premultiplied(p)
            counts[colour] = counts.get(colour, 0) + 1
    boxes = [(list(counts), spread(list(counts), counts))] if counts else []
    while boxes and len(boxes) < colours - 1:
        widest = max(range(len(boxes)), key=lambda i: boxes[i][1][0])
        box, (squares, channel, mean) = boxes[widest]
        if not squares:
            break
        halves = [[c for c in box if c[channel] <= mean], [c for c in box if c[channel] > mean]]
        boxes[widest:widest + 1] = [(half, spread(half, counts)) for half in halves]
    palette = [(0, 0, 0, 0)]
    index_of = {}
    for box, _ in boxes:
        weight = sum(counts[c] for c in box)
        r, g, b, a = (round(sum(c[channel] * counts[c] for c in box) / weight) for channel in range(4))
        palette.append((min(255, r * 255 // a), min(255, g * 255 // a), min(255, b * 255 // a), a))
        for c in box:
            index_of[c] = len(palette) - 1
    palette += [(0, 0, 0, 0)] * (colours - len(palette))
    return palette, [index_of[premultiplied(p)] if p[3] else 0 for p in pixels]


def placeholder(side: int) -> list[tuple[int, int, int, int]]:
    """A card for an entry without a picture yet: a dim disc with a question mark cut out of it."""
    mark = ["  ####  ", " ##  ## ", "     ## ", "    ##  ", "   ##   ", "   ##   ", "        ", "   ##   "]
    cell = side // 16
    out = []
    for y in range(side):
        for x in range(side):
            dx, dy = x - side / 2, y - side / 2
            inside = dx * dx + dy * dy < (side * 0.42) ** 2
            mx, my = (x - side // 4) // cell, (y - side // 4) // cell
            on_mark = 0 <= mx < 8 and 0 <= my < 8 and mark[my][mx] == "#"
            if not inside:
                out.append((0, 0, 0, 0))
            elif on_mark:
                out.append((0xA8, 0xB4, 0xE8, 255))
            else:
                out.append((0x30, 0x34, 0x48, 255))
    return out


def csm1(index: int) -> int:
    """Where the GS keeps palette entry INDEX: in each block of 32, entries 8-15 and 16-23 change places."""
    return index + 8 if index & 0x18 == 8 else index - 8 if index & 0x18 == 16 else index


def texture_file(pixels: list, side: int) -> bytes:
    """SIDE x SIDE RGBA pixels as a texture file load_texture_file reads."""
    palette, indexes = reduced(pixels, COLOURS)
    clut = bytearray(4 * COLOURS)
    for i, (r, g, b, a) in enumerate(palette):
        struct.pack_into("<4B", clut, 4 * csm1(i), r, g, b, (a * 0x80 + 127) // 255)
    header = bytearray(0x20)
    struct.pack_into("<II", header, 8, side, side)
    return bytes(header) + bytes(clut) + bytes(indexes)


# --- the file and the segment's tables --------------------------------------------------------------------------

def build(entries: list[dict], art: Path) -> tuple[bytes, int, int]:
    """The disc file, and its index's and a picture's length in sectors."""
    strings = bytearray()
    offsets: dict[str, int] = {}
    strings_at = HEADER.size + RECORD.size * len(entries)

    def string(text: str) -> int:
        if text not in offsets:
            offsets[text] = strings_at + len(strings)
            strings.extend(text.encode("ascii") + b"\0")
        return offsets[text]

    pictures = []
    for entry in entries:
        path = art / entry["picture"]
        if path.is_file():
            width, height, pixels = png_rgba(path.read_bytes())
            width, height, pixels = trimmed(width, height, pixels)
            pixels = fit(width, height, pixels, PICTURE_SIDE, PICTURE_ASPECT)
        else:
            print(f"  {entry['name']}: no {path.relative_to(ROOT)}, a placeholder card instead")
            pixels = placeholder(PICTURE_SIDE)
        pictures.append(padded(texture_file(pixels, PICTURE_SIDE)))
    path = art / ROW_PICTURE
    if not path.is_file():
        raise SystemExit(f"no {path.relative_to(ROOT)}: the Help page's picture of the Monsterpedia's row")
    width, height, pixels = png_rgba(path.read_bytes())
    pictures.append(padded(texture_file(cover(width, height, pixels, PICTURE_SIDE, ROW_PICTURE_SIZE), PICTURE_SIDE)))
    picture_sectors = len(pictures[0]) // SECTOR

    refs = [[string(entry[field]) for field in ("name", "size", "planet", "text")] for entry in entries]
    index_sectors = -(-(strings_at + len(strings)) // SECTOR)
    if index_sectors * SECTOR > 0xFFFF:
        raise SystemExit("the index has outgrown its 16-bit string offsets")
    index = bytearray(HEADER.pack(MAGIC, len(entries), PICTURE_SIDE))
    for i, (entry, ref) in enumerate(zip(entries, refs)):
        index += RECORD.pack(entry["slot"], *entry["bars"], *ref, index_sectors + i * picture_sectors, 0)
    index += strings
    return padded(bytes(index)) + b"".join(pictures), index_sectors, picture_sectors


def segment_tables(entries: list[dict], index_sectors: int, picture_sectors: int) -> str:
    row_picture = index_sectors + len(entries) * picture_sectors
    rows = sorted((c, e["slot"]) for e in entries for c in e["classes"])
    lines = ["/* generated by tools/gen_monsterpedia.py from text/monsterpedia.tsv; see src/monsterpedia.c */",
             f"const unsigned short ee_monsterpedia_classes[{len(rows) + 1}][2] = {{"]
    lines += [f"    {{ {c}, {slot} }}," for c, slot in rows]
    lines += ["    { 0xFFFF, 0 },", "};",
              f"const int ee_monsterpedia_index_sectors = {index_sectors};",
              f"const int ee_monsterpedia_picture_sectors = {picture_sectors};",
              f"const int ee_monsterpedia_row_picture = {row_picture};"]
    return "\n".join(lines) + "\n"


def main() -> int:
    entries = read_entries(ROOT / "text/monsterpedia.tsv")
    blob, index_sectors, picture_sectors = build(entries, ROOT / "art/monsterpedia")
    out = ROOT / "build/monsterpedia/monsterpedia.bin"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(blob)
    table = ROOT / "build/modseg/gen_monsterpedia.c"
    table.parent.mkdir(parents=True, exist_ok=True)
    table.write_text(segment_tables(entries, index_sectors, picture_sectors))
    print(f"wrote {out.relative_to(ROOT)}: {len(entries)} entries, {len(blob) // SECTOR} sectors "
          f"(index {index_sectors}, {picture_sectors} a picture); {table.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
