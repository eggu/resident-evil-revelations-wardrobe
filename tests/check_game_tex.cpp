// Host check against the game's own files: every 2D DXT1/DXT5 texture in the costume archives
// (chara\pl\pl<NNNN>\pl<NNNN>.arc) parses, and nothing else does. Usage: check_game_tex <nativePC\archive\game\chara\pl>
#include <cassert>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <string>
#include "../src/arc.h"

int main(int argc, char **argv) {
    if (argc < 2)
        return 1;
    DIR *dir = opendir(argv[1]);
    if (!dir)
        return printf("check_game_tex: no folder %s\n", argv[1]), 1;
    int parsed = 0, refused = 0, files = 0;
    while (dirent *d = readdir(dir)) {
        std::string name = d->d_name;
        if (name.compare(0, 2, "pl") || name.size() != 6)
            continue;
        std::ifstream in(std::string(argv[1]) + "/" + name + "/" + name + ".arc", std::ios::binary);
        std::vector<uint8_t> arc((std::istreambuf_iterator<char>(in)), {});
        if (arc.empty())
            continue;
        files++;
        for (const ArcEntry &e : arc_entries(arc.data(), arc.size())) {
            std::vector<uint8_t> tex;
            if (e.type != kTexType || !zlib_inflate(arc.data() + e.offset, e.packed, e.size, tex) || tex.size() < 20)
                continue;
            uint8_t format = tex[13], faces = tex[12];
            bool plain = faces == 1 && (format == 0x13 || format == 0x17 || format == 0x19 || format == 0x1f);
            TexInfo t;
            bool ok = tex_parse(tex.data(), tex.size(), t);
            if (ok != plain)
                printf("%s %s: format %#x faces %d parsed %d\n", name.c_str(), e.path.c_str(), format, faces, ok);
            assert(ok == plain);
            ok ? parsed++ : refused++;
        }
    }
    closedir(dir);
    printf("game textures: %d archives, %d parsed, %d refused (not 2D DXT)\n", files, parsed, refused);
    return files ? 0 : 1;
}
