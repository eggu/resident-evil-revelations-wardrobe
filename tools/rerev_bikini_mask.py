"""Gear mask for the Jill Bikini mod's colour map (pl1010_skin_BM, renamed pl1010_bikini_BM by src/jill.h).

The mod draws its swimsuit (mesh 16) and its gear on one map. Labels 1 and 2 (top, bottom) are left empty here:
src/parts.h bikini_mask() draws them over the swimsuit quadrant at load, after jill::split_uv moved its UVs. This file
labels the gear from 3 on, in GEAR order (src/parts.cpp kBikiniGear has the same order). Mesh numbers come from
renders of the mod's model (2026-12-16).

  uv run --with pillow --with numpy python tools/rerev_bikini_mask.py <Jill Bikini pl1010.arc> <Wardrobe\\jill\\1010\\_parts>
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
import rerev_model as m  # noqa: E402
import rerev_parts as p  # noqa: E402

GEAR = [('wetsuit', [15]), ('belt & holster', [19, 3]), ('vest', [20]), ('vest gear', [6, 11]),
        ('buckles', [5]), ('knife', [10]), ('wristbands', [8]), ('headset', [4, 14])]
MAP = 'pl1010_skin_bm'


def main() -> None:
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(1)
    archive, out = Path(sys.argv[1]), Path(sys.argv[2])
    found = {path.split('\\')[-1].lower(): v for path, v in p.maps_of(archive).items()}
    hit = found.get(MAP) or found.get('pl1010_bikini_bm')
    if not hit:
        sys.exit(f'{archive}: no {MAP} drawn by its model')
    entry, meshes = hit
    by_index = dict(meshes)
    missing = [i for _, ids in GEAR for i in ids if i not in by_index]
    if missing:
        sys.exit(f'{archive}: meshes {missing} do not draw {MAP} (not the Jill Bikini mod?)')
    img = p.tex_image(m.arc_data(entry))
    parts = [('top', []), ('bottom', [])] + [(n, [t for i in ids for t in by_index[i]]) for n, ids in GEAR]
    labels = p.labels_for(parts, img.size)
    h, w = labels.shape
    labels[h // 2:, :w // 2] = 0  # the swimsuit quadrant: bikini_mask()
    out.mkdir(parents=True, exist_ok=True)
    p.write_mask(out / 'pl1010_bikini_BM.z', labels)
    for k, (name, _) in enumerate(parts[2:], 3):
        print(k, name, p.median(img, labels == k), int((labels == k).sum()))


if __name__ == '__main__':
    main()
