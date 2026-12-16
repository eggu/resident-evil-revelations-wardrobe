// Host check of made part data (tools/rerev_parts.py): every <character>\<costume>\_parts\parts.ini parses with
// src/parts.h, every part has a texture, and every mask a Texture line names reads (u32 size, width, height, zlib
// labels) and holds its label. Usage: check_parts_data <out folder> (local/parts-out)
#include <cassert>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <map>
#include "../src/parts.h"

static std::vector<uint8_t> read(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
static std::vector<std::string> folders(const std::string &dir) {
    std::vector<std::string> out;
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *e = readdir(d))
            if (e->d_name[0] != '.')
                out.push_back(e->d_name);
        closedir(d);
    }
    return out;
}
int main(int argc, char **argv) {
    if (argc < 2)
        return 1;
    int costumes = 0, parts = 0, masked = 0;
    for (const std::string &ch : folders(argv[1]))
        for (const std::string &co : folders(std::string(argv[1]) + "/" + ch)) {
            std::string dir = std::string(argv[1]) + "/" + ch + "/" + co + "/_parts/";
            std::vector<uint8_t> ini = read(dir + "parts.ini");
            if (ini.empty())
                continue;
            costumes++;
            std::map<std::string, std::vector<uint8_t>> masks;
            for (const PartDef &d : parts_parse(std::string(ini.begin(), ini.end()))) {
                if (d.name == "skin")
                    continue;
                assert(!d.textures.empty());
                parts++;
                for (const PartTexture &t : d.textures) {
                    if (t.mask.empty())
                        continue;
                    if (!masks.count(t.mask)) {
                        std::vector<uint8_t> f = read(dir + t.mask), labels;
                        uint32_t head[3];
                        assert(f.size() > 12);
                        memcpy(head, f.data(), 12);
                        assert(zlib_inflate(f.data() + 12, f.size() - 12, head[0], labels) && labels.size() == (size_t)head[1] * head[2]);
                        masks[t.mask] = labels;
                    }
                    const std::vector<uint8_t> &l = masks[t.mask];
                    if (std::find(l.begin(), l.end(), (uint8_t)t.label) == l.end())
                        printf("%s/%s %s: label %d of %s not in its mask\n", ch.c_str(), co.c_str(), d.name.c_str(), t.label, t.mask.c_str());
                    masked++;
                }
            }
        }
    printf("part data: %d costumes, %d parts, %d masked textures\n", costumes, parts, masked);
    return costumes ? 0 : 1;
}
