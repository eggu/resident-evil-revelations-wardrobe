"""Reading Revelations archives, models (MOD 0xd2) and materials (MRL) for the part data tool (tools/rerev_parts.py).
RERev2 Wardrobe's tools/rev2_model.py: Revelations writes the same MOD 0xd2; its UV offsets were checked again on
Jill's pl1010 (0xcb68015, 0xdb7da014 and 0xb0983013 have no UV there either).


ARC v7: 80-byte rows (name 64, type hash, packed size, size & 0x1fffffff, offset), zlib entries.
MOD 0xd2: header u16 version, bones, meshes, materials; u32 vertices, indices, ...; offsets at 0x24.. (bones, groups,
material names, meshes, vertex buffer, index buffer). Materials are 128-byte names (RE6's 0xd3 has hashes); a
material's MRL row holds ~crc32(name). A mesh row is 48 bytes: u16 vertex count at +2; u32 at +4 = lod mask << 24 |
material << 12 | id; stride byte at +10; u32 base vertex, vertex buffer offset, format, first index, index count at +12.
Indices are u16 triangle lists (as RE6), counted from the vertex buffer offset (drawn over the maps, read as
strips, a tenth of the triangles crossed between UV islands; as lists none). UVs are half2 at a per-format offset (UV_AT).
MRL 0x22 (as RE6's 0x21): u32 material count, texture count, offsets; 76-byte texture rows (type, path at +12), 60-byte
material rows (name hash at +4, parameter offset at +0x34); parameters are 12 bytes, kind 3 = a texture (1-based).

"""
import struct
import sys
import zlib

TEX_TYPE, MOD_TYPE, MRL_TYPE = 0x241f5deb, 0x58a15856, 0x2749c8a8
# vertex format -> byte offset of the first half2 UV (RE6's offsets; 0x14d40020 is i16 position and weight, normal,
# tangent, four bone indices, then the UV at +20: read at +16 the bone indices look like tiny UVs). Checked by drawing
# the meshes over their maps: Claire's legs (uPl2250, uPl2260), Barry's hair (uPl2100Head). 0xcb68015, 0xdb7da014 and
# 0xb0983013 have no UV: each is the UV-less twin of a mesh above (the same geometry for shadows), left out.
UV_AT = {0x14d40020: 20, 0xc31f201c: 16, 0xa8fab018: 16}


def arc_entries(path):
    d = open(path, 'rb').read()
    if d[:4] != b'ARC\0':
        return []
    n = struct.unpack_from('<H', d, 6)[0]
    out = []
    for i in range(n):
        o = 8 + i * 80
        name = d[o:o + 64].split(b'\0')[0].decode('latin1')
        t, packed, size, off = struct.unpack_from('<IIII', d, o + 64)
        out.append((name, t, d, off, packed, size & 0x1fffffff))
    return out


def arc_data(e):
    return zlib.decompress(e[2][e[3]:e[3] + e[4]])


def name_hash(name):
    return zlib.crc32(name.encode('latin1')) ^ 0xffffffff


class Mesh:
    pass


def header(d):
    h = struct.unpack_from('<4sHHHHIIIIIIIIIIII', d, 0)
    if h[0] != b'MOD\0' or h[1] != 0xd2:
        raise ValueError('not MOD 0xd2')
    return h


def list_triangles(idx):
    """Triangles (index triples) of a triangle list, degenerate ones left out."""
    return [tuple(idx[t:t + 3]) for t in range(0, len(idx) - 2, 3) if len(set(idx[t:t + 3])) == 3]


def position_box(d):
    """(corner, step): a vertex at raw i16 q lies at corner + q * step (model units, about cm). One step for all three
    axes, the box over the largest raw value on each (they agree: 0.00712 on Claire's bodies), as RE6's 0xd3."""
    h = header(d)
    top = [1, 1, 1]
    for i in range(h[3]):
        o = h[14] + i * 48
        nv, stride = struct.unpack_from('<H', d, o + 2)[0], d[o + 10]
        base, off, fmt = struct.unpack_from('<III', d, o + 12)
        if fmt in UV_AT:
            for k in range(base, base + nv):
                q = struct.unpack_from('<3h', d, h[15] + off + k * stride)
                top = [max(top[a], q[a]) for a in range(3)]
    lo, hi = struct.unpack_from('<3f', d, 0x50), struct.unpack_from('<3f', d, 0x60)
    return lo, sorted((hi[a] - lo[a]) / top[a] for a in range(3))[1]


def material_names(d):
    h = header(d)
    return [d[h[13] + i * 128:h[13] + i * 128 + 128].split(b'\0')[0].decode('latin1') for i in range(h[4])]


def mod_meshes(d, lod=1):
    """Meshes of the LOD (mask bit) with UVs: material index, id, triangles as (uv, uv, uv) and positions (raw)."""
    h = header(d)
    count, mesh_at, vb, ib = h[3], h[14], h[15], h[16]
    out = []
    for i in range(count):
        o = mesh_at + i * 48
        word = struct.unpack_from('<I', d, o + 4)[0]
        stride = d[o + 10]
        base, off, fmt, first, n = struct.unpack_from('<IIIII', d, o + 12)
        if not (word >> 24) & lod or fmt not in UV_AT:
            continue
        m = Mesh()
        m.index, m.material, m.id, m.fmt, m.lod = i, (word >> 12) & 0xfff, word & 0xfff, fmt, word >> 24
        tris = list_triangles(struct.unpack_from('<%dH' % n, d, ib + first * 2))
        at = vb + off + UV_AT[fmt]
        uv = {k: struct.unpack_from('<ee', d, at + k * stride) for k in {k for t in tris for k in t}}
        m.triangles = [(uv[a], uv[b], uv[c]) for a, b, c in tris]
        m.positions = [tuple(struct.unpack_from('<3h', d, vb + off + k * stride) for k in t) for t in tris]
        out.append(m)
    return out


def mrl_materials(d):
    """name hash -> texture paths the material uses (in parameter order)."""
    if d[:4] != b'MRL\0':
        return {}
    mats, texs, _, tex_at, mat_at = struct.unpack_from('<IIIII', d, 8)
    paths = [d[tex_at + i * 76 + 12:tex_at + i * 76 + 76].split(b'\0')[0].decode('latin1') for i in range(texs)]
    rows = [struct.unpack_from('<15I', d, mat_at + i * 60) for i in range(mats)]
    starts = sorted(r[13] for r in rows)
    out = {}
    for r in rows:
        start = r[13]
        end = next((s for s in starts if s > start), len(d))
        used = []
        for p in range(start, end - 11, 12):
            info, value, _ = struct.unpack_from('<III', d, p)
            if (info >> 8) & 0xff != 0xcd:  # past the parameter rows (constant data follows)
                break
            if info & 0xf == 3 and 0 < value <= texs:
                used.append(paths[value - 1])
        out[r[1]] = used
    return out


def model_textures(entries, model):
    """mesh material index -> the colour (_BM) map its material draws, for one model entry of an archive."""
    d = arc_data(model)
    mrl = [e for e in entries if e[1] == MRL_TYPE and e[0] == model[0]]
    mats = mrl_materials(arc_data(mrl[0])) if mrl else {}
    out = {}
    for i, name in enumerate(material_names(d)):
        bm = [t for t in mats.get(name_hash(name), []) if t.lower().endswith('_bm') and 'pl_dummy' not in t.lower()]
        if bm:
            out[i] = bm[0]
    return out
