// File reading and writing of the stocking generator, and one layer's maps: shared by stockings_gen.h and
// stocking_tiles.h. Plain C++ and stdio.
#pragma once
#include <cstdio>
#include <string>
#include <vector>
#include "arc.h"

namespace stocking_gen {
inline bool read_all(const std::string &path, std::vector<uint8_t> &out) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(size > 0 ? (size_t)size : 0);
    bool okay = size > 0 && fread(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return okay;
}
// A file made by the exporter: `words` 32-bit values (the first is the unpacked size), then a zlib stream.
inline bool read_packed(const std::string &path, int words, uint32_t *header, std::vector<uint8_t> &out) {
    std::vector<uint8_t> file;
    if (!read_all(path, file) || file.size() < (size_t)words * 4)
        return false;
    memcpy(header, file.data(), words * 4);
    return zlib_inflate(file.data() + words * 4, file.size() - words * 4, header[0], out);
}
inline bool write_all(const std::string &path, const std::vector<uint8_t> &data) {
    std::string partial = path + ".tmp"; // never half a file under its name
    FILE *f = fopen(partial.c_str(), "wb");
    if (!f)
        return false;
    bool okay = fwrite(data.data(), 1, data.size(), f) == data.size();
    okay = !fclose(f) && okay;
    remove(path.c_str());
    return okay && !rename(partial.c_str(), path.c_str());
}
struct Maps { // one layer's maps; empty when the layer is missing
    std::vector<uint8_t> cover, shade, gloss, normal;
    bool load(const std::string &folder, size_t texels) {
        uint32_t size;
        return read_packed(folder + "/cover.z", 1, &size, cover) && read_packed(folder + "/shade.z", 1, &size, shade) &&
               read_packed(folder + "/gloss.z", 1, &size, gloss) && read_packed(folder + "/nm.z", 1, &size, normal) && cover.size() == texels &&
               shade.size() == texels && gloss.size() == texels / 4;
    }
};
} // namespace stocking_gen
