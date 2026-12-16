"""Part data for RERev Wardrobe from Revelations' own costume archives: Wardrobe\\<character>\\<costume>\\_parts\\
(parts.ini and label masks, the format of RE5 Wardrobe's _parts folders; src/parts.h reads it).

Revelations paints a whole costume on one colour map (pl1010_skin_BM: the suit, its stripes, the gear and the hands),
and its models draw each piece as a mesh of its own. So a map drawn by several meshes gets a label mask: each part is
the UV triangles of its meshes (LOD 1, tools/rerev_model.py), grown by MARGIN texels into texels no mesh covers;
where two parts meet the earlier one wins. A map drawn by one part is that part whole (face, hair, eyelashes).
Part names come from tools/rerev_parts_names.json (costume -> map -> mesh index -> name, made by looking at the
sheets this writes, one panel per mesh); a mesh not named there is "<word> mesh <index>"; named "-" it is left out. Names starting with "skin" are members of the group
"skin" (RE5 Wardrobe paints those on the game's own costume only). Default= is the median colour of a part's texels.

  uv run --with pillow --with numpy python tools/rerev_parts.py <...\\nativePC\\archive\\game\\chara\\pl> <out folder>
      [--sheets <folder>] [costume number ...]
"""
import io
import json
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).parent))
import rerev_model as m  # noqa: E402

# src/costumes.h kRevCharacters / kRevCostumes
CHARACTERS = {'0': 'chris', '1': 'jill', '2': 'parker', '3': 'jessica', '4': 'keith', '5': 'quint', '6': 'obrian',
              '7': 'raymond', '8': 'morgan', '9': 'norman', 'a': 'rachael', 'b': 'hunk'}
COSTUMES = ['1000', '1010', '1020', '1030', '1040', '1050', '1060', '1070', '1080', '1090', '10a0', '10b0', '1100', '1110',
            '1120', '1130', '1140', '1150', '1200', '1210', '1220', '1230', '1240', '1250', '1300', '1310', '1330', '1400', '1420']
# a whole map's word (pl1010_hair00_BM: hair) -> its part
WORDS = {'face': 'skin face', 'head': 'skin face', 'hair': 'hair', 'matuge': 'eyelashes', 'eye': 'eyes', 'skin': 'body',
         'wp': 'weapon'}
MARGIN = 2
MASK_MAX = 1024  # a mask's longer side; the game samples it by UV at any level size


def tex_image(t):
    """RGB image of a TEX 0x9d / 0xa09d top level (DXT1 0x13/0x14/0x19, DXT5 0x17/0x18/0x1f)."""
    _, b, c = struct.unpack_from('<III', t, 4)
    w, h, fmt = (b >> 6) & 0x1fff, (b >> 19) & 0x1fff, (c >> 8) & 0xff
    off = struct.unpack_from('<I', t, 16)[0]
    four = b'DXT1' if fmt in (0x13, 0x14, 0x19) else b'DXT5'
    size = max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * (8 if four == b'DXT1' else 16)
    dds = struct.pack('<4sIIIIIII44xII4s20xI16x', b'DDS ', 124, 0x81007, h, w, size, 0, 1, 32, 4, four, 0x1000) + t[off:off + size]
    return Image.open(io.BytesIO(dds)).convert('RGB')


def word_of(path):
    """model\\chara\\pl\\pl1010\\pl1010_hair00_BM -> hair."""
    name = path.split('\\')[-1].lower()
    core = name[:-3].split('_', 1)[-1] if name.endswith('_bm') else name
    return ''.join(ch for ch in core if not ch.isdigit()) or core


def maps_of(archive):
    """map path -> (texture entry, [(mesh index, triangles)]) for the _BM maps the archive's models draw."""
    entries = m.arc_entries(str(archive))
    textures = {e[0].lower(): e for e in entries if e[1] == m.TEX_TYPE}
    out = {}
    for model in (e for e in entries if e[1] == m.MOD_TYPE):
        drawn = m.model_textures(entries, model)
        for mesh in m.mod_meshes(m.arc_data(model)):
            t = drawn.get(mesh.material)
            if t and t.lower() in textures and t.lower().startswith('model\\chara\\'):
                out.setdefault(t, (textures[t.lower()], []))[1].append((mesh.index, mesh.triangles))
    return out


def labels_for(parts, size):
    """uint8 labels (h x w): part k (1-based, in order) where its triangles are, grown by MARGIN into free texels."""
    w, h = size
    labels = np.zeros((h, w), np.uint8)
    for k, (_, triangles) in enumerate(parts, 1):
        img = Image.new('L', size, 0)
        draw = ImageDraw.Draw(img)
        for tri in triangles:
            draw.polygon([(u * w, v * h) for u, v in tri], fill=255)
        mine = np.asarray(img) > 0
        labels[mine & (labels == 0)] = k
    for _ in range(MARGIN):  # one ring at a time, each label into the free texels next to it
        grown = labels.copy()
        for k in range(1, len(parts) + 1):
            ring = np.asarray(Image.fromarray((labels == k).astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(3))) > 0
            grown[ring & (grown == 0)] = k
        labels = grown
    return labels


def write_mask(path, labels):
    h, w = labels.shape
    data = labels.tobytes()
    path.write_bytes(struct.pack('<3I', len(data), w, h) + zlib.compress(data, 6))


def median(img, select):
    px = np.asarray(img)[select] if select is not None else np.asarray(img).reshape(-1, 3)
    return tuple(int(v) for v in np.median(px, axis=0)) if len(px) else (128, 128, 128)


def build(folder, out, number, names, sheets):
    archive = Path(folder) / f'pl{number}' / f'pl{number}.arc'
    character = CHARACTERS.get(number[2])
    if not archive.exists() or not character:
        return None
    lines = [f"; RERev Wardrobe part data, made by tools/rerev_parts.py from the game's own pl{number}.arc"]
    sections = []  # (name, group, default, [texture lines])
    target = Path(out) / character / number / '_parts'
    target.mkdir(parents=True, exist_ok=True)
    for path, (entry, meshes) in sorted(maps_of(archive).items()):
        short = path.split('\\')[-1]
        # costumes drawing another's maps (pl1400: pl1000's) take its names: the table is looked up by map name
        named = names.get(number, {}).get(short) or next((n[short] for n in names.values() if short in n), {})
        word = word_of(path)
        whole = word in WORDS and word != 'skin' or len(meshes) == 1  # a face, hair or eyelash map: one part
        parts = {}  # part name -> triangles, in first-mesh order
        for index, triangles in meshes:
            name = WORDS.get(word, word) if whole else named.get(str(index)) or f'{WORDS.get(word, word)} mesh {index}'
            parts.setdefault(name, []).extend(triangles)
        parts = [(n, t) for n, t in parts.items() if n != '-']  # "-": a mesh left out (not a piece of its own)
        img = tex_image(m.arc_data(entry))
        if len(parts) == 1:
            name, triangles = parts[0]
            sections.append((name, median(img, None), [f'Texture={path}']))
            continue
        scale = min(1.0, MASK_MAX / max(img.size))
        size = (max(1, round(img.size[0] * scale)), max(1, round(img.size[1] * scale)))
        labels = labels_for(parts, size)
        mask = short + '.z'
        write_mask(target / mask, labels)
        full = np.asarray(Image.fromarray(labels).resize(img.size, Image.NEAREST))
        for k, (name, _) in enumerate(parts, 1):
            sections.append((name, median(img, full == k), [f'Texture={path} {mask} {k}']))
        if sheets:  # by mesh, as the names table goes
            by_mesh = [(f'mesh {i}: {named.get(str(i), "?")}', t) for i, t in meshes]
            sheet(img, labels_for(by_mesh, size), by_mesh, Path(sheets) / f'{number}_{short}.png')
    merged = {}  # one section per name (a name may span maps)
    for name, colour, tex in sections:
        merged.setdefault(name, [colour, []])[1].extend(tex)
    if any(n.startswith('skin') for n in merged):
        lines += ['[skin]', '; a group: its colour goes to every member without a row of its own', 'Default=128,128,128']
    for name, (colour, tex) in merged.items():
        lines.append(f'[{name}]')
        if name.startswith('skin'):
            lines.append('Group=skin')
        lines.append('Default=%d,%d,%d' % colour)
        lines += tex
    (target / 'parts.ini').write_text('\r\n'.join(lines) + '\r\n')
    return character, list(merged)


def sheet(img, labels, parts, out):
    """The map in colour, then one panel per part: its texels tinted red over the map, with its name."""
    colour = img.resize((384, 384))
    base = np.asarray(colour).astype(np.float32)
    small = np.asarray(Image.fromarray(labels).resize((384, 384), Image.NEAREST))
    cols = 4
    rows = (len(parts) + 1 + cols - 1) // cols
    canvas = Image.new('RGB', (384 * cols, 384 * rows))
    canvas.paste(colour, (0, 0))
    for k, (name, _) in enumerate(parts, 1):
        panel = base * 0.45
        on = small == k
        panel[on] = base[on] * 0.5 + np.array([255, 0, 0]) * 0.5
        p = Image.fromarray(panel.astype(np.uint8))
        ImageDraw.Draw(p).text((4, 4), name, fill=(255, 255, 0))
        canvas.paste(p, ((k % cols) * 384, (k // cols) * 384))
    out.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out)


def main():
    args = sys.argv[1:]
    sheets = None
    if '--sheets' in args:
        i = args.index('--sheets')
        sheets = args[i + 1]
        del args[i:i + 2]
    if len(args) < 2:
        print(__doc__)
        return
    folder, out, numbers = args[0], args[1], args[2:] or COSTUMES
    table = Path(__file__).parent / 'rerev_parts_names.json'
    names = json.loads(table.read_text()) if table.exists() else {}
    for number in numbers:
        made = build(folder, out, number, names, sheets)
        print(number, '-' if not made else f'{made[0]}: {", ".join(made[1])}')


if __name__ == '__main__':
    main()
