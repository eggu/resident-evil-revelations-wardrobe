// Reading MT Framework archives (ARC version 7) and texture headers (TEX version 0x9d, Revelations' 0xa09d) without the game, so a variant's
// textures can be put into the running game. Pure code: tests/test_arc.cpp runs it on the host.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// ---- zlib inflate (RFC 1950/1951): canonical Huffman codes of up to 10 bits by one table lookup, longer ones bit by bit ----
namespace inflate_detail {
struct Bits {
    const uint8_t *in;
    size_t size, pos = 0;
    uint64_t hold = 0; // bits read ahead, the next one lowest
    int count = 0;
    bool fail = false;
    void fill(int need) { // whole bytes until `need` bits are held, or the input ends
        while (count < need && pos < size)
            hold |= (uint64_t)in[pos++] << count, count += 8;
    }
    int bits(int need) {
        fill(need);
        if (count < need)
            return fail = true, 0;
        int v = (int)(hold & ((1u << need) - 1));
        hold >>= need, count -= need;
        return v;
    }
    void align() { // to the byte boundary: the whole bytes read ahead go back to the input
        pos -= count / 8, hold = 0, count = 0;
    }
};
struct Huffman {
    static constexpr int kFast = 10;
    short count[16], symbol[288];
    uint16_t fast[1 << kFast]; // the next kFast bits -> length << 9 | symbol; 0: a longer code (or none)
    // Returns false for an over-subscribed set of code lengths.
    bool build(const short *length, int n) {
        memset(count, 0, sizeof count);
        for (int i = 0; i < n; i++)
            count[length[i]]++;
        int left = 1;
        for (int len = 1; len < 16; len++) {
            left = (left << 1) - count[len];
            if (left < 0)
                return false;
        }
        short offset[16];
        offset[1] = 0;
        for (int len = 1; len < 15; len++)
            offset[len + 1] = (short)(offset[len] + count[len]);
        for (int i = 0; i < n; i++)
            if (length[i])
                symbol[offset[length[i]]++] = (short)i;
        memset(fast, 0, sizeof fast);
        int code = 0, index = 0; // the canonical codes in `symbol` order, as decode_slow walks them
        for (int len = 1; len <= kFast; len++, code <<= 1)
            for (int k = 0; k < count[len]; k++, code++, index++) {
                int reversed = 0; // the stream holds a code's first bit lowest
                for (int b = 0; b < len; b++)
                    reversed |= ((code >> b) & 1) << (len - 1 - b);
                for (int at = reversed; at < (1 << kFast); at += 1 << len)
                    fast[at] = (uint16_t)(len << 9 | symbol[index]);
            }
        return true;
    }
    int decode_slow(Bits &s) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; len++) {
            code |= s.bits(1);
            int n = count[len];
            if (code - n < first)
                return symbol[index + (code - first)];
            index += n, first += n;
            first <<= 1, code <<= 1;
        }
        return -1;
    }
    int decode(Bits &s) const {
        s.fill(kFast);
        if (s.count >= kFast)
            if (uint16_t e = fast[s.hold & ((1u << kFast) - 1)]) {
                s.hold >>= e >> 9, s.count -= e >> 9;
                return e & 511;
            }
        return decode_slow(s); // a longer code, or the last bits of the input
    }
};
// Appends to out[0, n) (out.size() is the room).
inline bool codes(Bits &s, std::vector<uint8_t> &out, size_t &n, const Huffman &lit, const Huffman &dist) {
    static const short lbase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const short lext[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const short dbase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const short dext[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    uint8_t *o = out.data();
    size_t limit = out.size();
    for (;;) {
        int sym = lit.decode(s);
        if (sym < 0 || s.fail)
            return false;
        if (sym < 256) {
            if (n >= limit)
                return false;
            o[n++] = (uint8_t)sym;
        } else if (sym == 256) {
            return true;
        } else {
            if ((sym -= 257) >= 29)
                return false;
            size_t len = (size_t)lbase[sym] + s.bits(lext[sym]);
            int d = dist.decode(s);
            if (d < 0 || d >= 30)
                return false;
            size_t back = (size_t)dbase[d] + s.bits(dext[d]);
            if (s.fail || back > n)
                return false;
            size_t from = n - back, room = limit - n, copy = len < room ? len : room;
            if (back == 1) // a run of one byte
                memset(o + n, o[from], copy);
            else if (back >= 8 && copy + 8 <= room) // eight bytes at a time, each read before it is written; the
                for (size_t done = 0; done < copy; done += 8) // overrun past `copy` is written over later or cut off
                    memcpy(o + n + done, o + from + done, 8);
            else // `back` bytes at a time: each piece is whole before the next one repeats it
                for (size_t done = 0; done < copy;) {
                    size_t piece = copy - done < back ? copy - done : back;
                    memcpy(o + n + done, o + from + done, piece);
                    done += piece;
                }
            n += copy;
            if (len > room) // past the size (a prefix ends here, full)
                return false;
        }
    }
}
} // namespace inflate_detail

// Inflates a zlib stream of known output size; false when the data is damaged or does not give exactly that size.
// With prefix, only the stream's first `expected` bytes (a texture's header without its pixels).
inline bool zlib_inflate(const uint8_t *in, size_t size, size_t expected, std::vector<uint8_t> &out, bool prefix = false) {
    using namespace inflate_detail;
    out.resize(expected); // written in place, then cut to what was written
    size_t n = 0;
    auto done = [&](bool okay) { return out.resize(n), okay; };
    if (size < 2 || (in[0] & 0x0f) != 8 || ((in[0] << 8) | in[1]) % 31 || (in[1] & 0x20))
        return done(false);
    Bits s{in + 2, size - 2};
    static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    for (int last = 0; !last;) {
        last = s.bits(1);
        int type = s.bits(2);
        if (s.fail)
            return done(false);
        if (type == 0) {
            s.align();
            if (s.pos + 4 > s.size)
                return done(false);
            size_t len = s.in[s.pos] | (s.in[s.pos + 1] << 8), inverse = s.in[s.pos + 2] | (s.in[s.pos + 3] << 8);
            s.pos += 4;
            if (len != (~inverse & 0xffff) || s.pos + len > s.size)
                return done(false);
            if (n + len > expected) {
                memcpy(out.data() + n, s.in + s.pos, expected - n), n = expected;
                return done(prefix);
            }
            if (len)
                memcpy(out.data() + n, s.in + s.pos, len);
            n += len, s.pos += len;
        } else if (type == 1 || type == 2) {
            short lengths[320];
            Huffman lit, dist;
            if (type == 1) {
                int i = 0;
                for (; i < 144; i++) lengths[i] = 8;
                for (; i < 256; i++) lengths[i] = 9;
                for (; i < 280; i++) lengths[i] = 7;
                for (; i < 288; i++) lengths[i] = 8;
                lit.build(lengths, 288);
                for (i = 0; i < 30; i++) lengths[i] = 5;
                dist.build(lengths, 30);
            } else {
                int nlen = s.bits(5) + 257, ndist = s.bits(5) + 1, ncode = s.bits(4) + 4;
                if (s.fail || nlen > 286 || ndist > 30)
                    return done(false);
                short pre[19] = {};
                for (int i = 0; i < ncode; i++)
                    pre[order[i]] = (short)s.bits(3);
                Huffman lencode;
                if (!lencode.build(pre, 19))
                    return done(false);
                for (int i = 0; i < nlen + ndist;) {
                    int sym = lencode.decode(s);
                    if (sym < 0 || s.fail)
                        return done(false);
                    if (sym < 16) {
                        lengths[i++] = (short)sym;
                        continue;
                    }
                    int value = 0, repeat;
                    if (sym == 16) {
                        if (!i)
                            return done(false);
                        value = lengths[i - 1], repeat = 3 + s.bits(2);
                    } else
                        repeat = sym == 17 ? 3 + s.bits(3) : 11 + s.bits(7);
                    if (i + repeat > nlen + ndist)
                        return done(false);
                    while (repeat--)
                        lengths[i++] = (short)value;
                }
                if (!lengths[256] || !lit.build(lengths, nlen) || !dist.build(lengths + nlen, ndist))
                    return done(false);
            }
            if (!codes(s, out, n, lit, dist))
                return done(prefix && n == expected);
        } else
            return done(false);
    }
    return done(n == expected);
}

// ---- ARC ----
static const uint32_t kTexType = 0x241f5deb, kModelType = 0x58a15856;
struct ArcEntry {
    std::string path; // as the game names the resource: backslashes, no extension
    uint32_t type = 0;
    size_t packed = 0, size = 0, offset = 0;
    uint32_t sizeField = 0; // the size as stored, with the flags in its top bits
};
// The entry table of an archive image; empty when it is not an ARC version 7 or an entry points outside the file.
// `data` may hold the table alone when fileSize says how long the whole file is.
inline std::vector<ArcEntry> arc_entries(const uint8_t *data, size_t size, size_t fileSize = 0) {
    fileSize = fileSize ? fileSize : size;
    std::vector<ArcEntry> out;
    if (size < 8 || memcmp(data, "ARC\0", 4) || (data[4] | (data[5] << 8)) != 7)
        return out;
    size_t count = data[6] | (data[7] << 8);
    if (8 + count * 80 > size)
        return out;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *e = data + 8 + i * 80;
        uint32_t field[4];
        memcpy(field, e + 64, sizeof field);
        ArcEntry a;
        a.path.assign((const char *)e, strnlen((const char *)e, 64));
        a.type = field[0], a.packed = field[1], a.size = field[2] & 0x1fffffff, a.offset = field[3]; // the top bits are flags
        a.sizeField = field[2];
        if (a.offset > fileSize || a.packed > fileSize - a.offset)
            return std::vector<ArcEntry>();
        out.push_back(a);
    }
    return out;
}

// An entry to write: its table fields, and the archive image its packed bytes are in.
struct ArcPiece {
    ArcEntry entry;
    const uint8_t *archive;
};
// The head of an archive of these entries, padded to where their packed data begins, one after another in this order.
// Empty for a path over 63 characters.
inline std::vector<uint8_t> arc_header(const std::vector<ArcEntry> &entries) {
    size_t head = 8 + entries.size() * 80, offset = (head + 0x7fff) / 0x8000 * 0x8000;
    std::vector<uint8_t> out(offset, 0);
    memcpy(out.data(), "ARC\0\x07\0", 6);
    out[6] = (uint8_t)entries.size(), out[7] = (uint8_t)(entries.size() >> 8);
    for (size_t i = 0; i < entries.size(); i++) {
        const ArcEntry &e = entries[i];
        if (e.path.size() > 63)
            return std::vector<uint8_t>();
        uint8_t *row = &out[8 + i * 80];
        memcpy(row, e.path.data(), e.path.size());
        uint32_t field[4] = {e.type, (uint32_t)e.packed, e.sizeField, (uint32_t)offset};
        memcpy(row + 64, field, sizeof field);
        offset += e.packed;
    }
    return out;
}
// Writes an archive from pieces of other archives; packed data is copied as it is. Empty for a path over 63 characters.
inline std::vector<uint8_t> arc_write(const std::vector<ArcPiece> &pieces) {
    std::vector<ArcEntry> entries;
    for (const ArcPiece &p : pieces)
        entries.push_back(p.entry);
    std::vector<uint8_t> out = arc_header(entries);
    if (out.empty())
        return out;
    for (const ArcPiece &p : pieces)
        out.insert(out.end(), p.archive + p.entry.offset, p.archive + p.entry.offset + p.entry.packed);
    return out;
}
// The main model of an archive: its largest model under model\chara\ (Revelations; Revelations 2's data\chara\, RE5's pawn\) (a costume or
// figure also carries small weapon models).
inline const ArcEntry *arc_main_model(const std::vector<ArcEntry> &entries) {
    const ArcEntry *best = nullptr;
    for (const ArcEntry &e : entries)
        if (e.type == kModelType && (e.path.compare(0, 12, "model\\chara\\") == 0 || e.path.compare(0, 11, "data\\chara\\") == 0 || e.path.compare(0, 5, "pawn\\") == 0) && (!best || e.size > best->size))
            best = &e;
    return best;
}
// A figure archive showing a costume archive's model and textures instead of its own, in the figure's pose.
// Entries the costume has under the same name replace the figure's; when the costume's main model has another name
// (another costume in this figure's place) it takes the figure's main model's name; the costume's textures the figure
// does not have are added when they are in the top folder of its main model (model\, pawn\: not its HUD textures).
// Empty when either archive cannot be read.
inline std::vector<uint8_t> figure_compose(const std::vector<uint8_t> &figure, const std::vector<uint8_t> &costume) {
    std::vector<ArcEntry> fig = arc_entries(figure.data(), figure.size()), cos = arc_entries(costume.data(), costume.size());
    const ArcEntry *figModel = arc_main_model(fig), *cosModel = arc_main_model(cos);
    if (fig.empty() || cos.empty() || !figModel || !cosModel)
        return std::vector<uint8_t>();
    auto in = [](const std::vector<ArcEntry> &list, const ArcEntry &e) -> const ArcEntry * {
        for (const ArcEntry &o : list)
            if (o.type == e.type && o.path == e.path)
                return &o;
        return nullptr;
    };
    std::vector<ArcPiece> pieces;
    for (const ArcEntry &e : fig) {
        if (const ArcEntry *same = in(cos, e))
            pieces.push_back(ArcPiece{*same, costume.data()});
        else if (&e == figModel) {
            ArcEntry renamed = *cosModel;
            renamed.path = e.path;
            pieces.push_back(ArcPiece{renamed, costume.data()});
        } else
            pieces.push_back(ArcPiece{e, figure.data()});
    }
    size_t top = cosModel->path.find('\\') + 1;
    for (const ArcEntry &e : cos)
        if (e.type == kTexType && !in(fig, e) && e.path.compare(0, top, cosModel->path, 0, top) == 0)
            pieces.push_back(ArcPiece{e, costume.data()});
    return arc_write(pieces);
}

// ---- TEX ----
struct TexInfo {
    int width = 0, height = 0, mips = 0;
    uint32_t format = 0; // FourCC 'DXT1'/'DXT5', or 21 for uncompressed A8R8G8B8
    float scale[4] = {};  // colour scale
    std::vector<size_t> offsets, sizes; // each mip's place in the file
};
// Size in bytes of one mip level, 0 for a format this code does not handle.
inline size_t tex_level_size(uint32_t format, int width, int height) {
    size_t w = width > 1 ? (size_t)width : 1, h = height > 1 ? (size_t)height : 1;
    if (format == 0x31545844 || format == 0x35545844) // DXT1, DXT5: 4x4 blocks of 8 or 16 bytes
        return ((w + 3) / 4) * ((h + 3) / 4) * (format == 0x31545844 ? 8 : 16);
    return format == 21 ? w * h * 4 : 0;
}
// TEX version 0x9d (Revelations 2, RE6's layout; Revelations writes 0xa09d): "TEX\0", u32 0x2000209d, u32 mips |
// width << 6 | height << 19, u32 faces | format << 8 | 1 << 16, then a u32 offset per mip. Format 0x13 or 0x14 (and
// 0x19, specular) is DXT1 blocks, 0x17 or 0x18 (and 0x1f, normal) DXT5; Revelations' costumes use 0x13, 0x17, 0x19
// and 0x1f (tests/check_game_tex.cpp). There is no colour scale: `scale` reads 1. Levels under 4 texels may be kept
// short; `sizes` is what the level holds of its blocks, so a short level is left alone. False for cube maps, other
// formats and damage.
inline bool tex_parse(const uint8_t *data, size_t size, TexInfo &out) {
    uint32_t v[3];
    if (size < 20 || memcmp(data, "TEX\0", 4))
        return false;
    memcpy(v, data + 4, sizeof v);
    out = TexInfo();
    uint8_t format = (uint8_t)(v[2] >> 8);
    out.format = format == 0x13 || format == 0x14 || format == 0x19 ? 0x31545844 : format == 0x17 || format == 0x18 || format == 0x1f ? 0x35545844 : 0;
    out.mips = v[1] & 0x3f, out.width = (v[1] >> 6) & 0x1fff, out.height = (v[1] >> 19) & 0x1fff;
    for (float &f : out.scale)
        f = 1;
    if (((v[0] & 0xffff) != 0x209d && (v[0] & 0xffff) != 0xa09d) || (v[0] >> 24 & 0xf) || (v[2] & 0xff) != 1 || !out.format || !out.mips || out.mips > 14 ||
        !out.width || !out.height || 16 + (size_t)out.mips * 4 > size)
        return false;
    std::vector<uint32_t> at(out.mips);
    memcpy(at.data(), data + 16, at.size() * 4);
    for (int i = 0; i < out.mips; i++) {
        size_t end = i + 1 < out.mips ? at[i + 1] : size, want = tex_level_size(out.format, out.width >> i, out.height >> i);
        if (at[i] < 16 + (size_t)out.mips * 4 || at[i] > end || end > size)
            return false;
        size_t have = end - at[i];
        if (have < want && (out.width >> i) >= 4 && (out.height >> i) >= 4)
            return false;
        out.offsets.push_back(at[i]), out.sizes.push_back(have < want ? have : want);
    }
    return true;
}
