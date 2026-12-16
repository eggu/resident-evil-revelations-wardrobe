// c++ -std=c++17 tests/test_source_id.cpp -o build/test_source_id && build/test_source_id
#include <cassert>
#include <cstdio>
#include "../src/source_id.h"
#include "arc_vectors.h"

int main() {
    // A prefix of a stream: its first bytes, from every kind of block; a whole-stream inflate still wants the exact size.
    std::vector<uint8_t> whole, part;
    assert(zlib_inflate(kLevel9, sizeof kLevel9, kPlainSize, whole));
    for (const auto &z : {std::make_pair(kLevel9, sizeof kLevel9), std::make_pair(kLevel1, sizeof kLevel1), std::make_pair(kStored, sizeof kStored)})
        for (size_t n : {(size_t)1, (size_t)0x18, (size_t)kPlainSize - 1, (size_t)kPlainSize})
            assert(zlib_inflate(z.first, z.second, n, part, true) && part.size() == n && !memcmp(part.data(), whole.data(), n));
    assert(!zlib_inflate(kLevel9, sizeof kLevel9, kPlainSize + 1, part, true)); // longer than the stream
    assert(!zlib_inflate(kLevel9, sizeof kLevel9, kPlainSize - 1, part));

    // The test archive: model "hello model", an 8x8 DXT1 diffuse. 0xc1ef1641 is tools/stocking_data.py's source_id for it.
    std::vector<size_t> reads;
    auto read = [&](size_t offset, size_t size, std::vector<uint8_t> &out) {
        if (offset > sizeof kArc || size > sizeof kArc - offset)
            return false;
        reads.push_back(size);
        return out.assign(kArc + offset, kArc + offset + size), true;
    };
    assert(source_id(std::vector<uint8_t>{'h', 'e', 'l', 'l', 'o', ' ', 'm', 'o', 'd', 'e', 'l'}, 8, 8, 0x31545844) == 0xc1ef1641u);
    assert(archive_source_id(read, sizeof kArc, "pawn\\pl\\tex_BM") == 0xc1ef1641u);
    assert(reads.size() == 4); // header, table, model, texture: nothing else
    assert(source_id({}, 16, 8, 0x31545844) != source_id({}, 8, 16, 0x31545844)); // the texture's size counts
    assert(archive_source_id(read, sizeof kArc, "pawn\\pl\\other_BM") == 0); // no such texture
    assert(archive_source_id(read, sizeof kArc - 1, "pawn\\pl\\tex_BM") == 0); // an entry outside the file
    puts("source id: ok");
}
