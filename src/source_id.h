// Which legs a variant has, so stocking data is only used on the legs it was made from: tools/stocking_data.py writes
// the id into stockings.ini ([Source] Id). FNV-1a over the inflated main model, then the leg diffuse texture's width,
// height and format (u32 each, little-endian): one model ships with leg maps of several sizes. Pure code:
// tests/test_source_id.cpp runs it on the host.
#pragma once
#include "arc.h"

inline uint32_t source_id(const std::vector<uint8_t> &model, uint32_t width, uint32_t height, uint32_t format) {
    uint32_t hash = 2166136261u;
    for (uint8_t v : model)
        hash = (hash ^ v) * 16777619u;
    for (uint32_t field : {width, height, format})
        for (int i = 0; i < 4; i++)
            hash = (hash ^ (uint8_t)(field >> (i * 8))) * 16777619u;
    return hash;
}
// The id of an archive for the leg diffuse texture `diffuse`, reading only its table, its main model and the start of
// that texture through read(offset, size, out); 0 when one of them is missing or damaged.
template <class Read> uint32_t archive_source_id(Read read, size_t fileSize, const std::string &diffuse) {
    std::vector<uint8_t> table, packed, model, head;
    if (!read(0, 8, table))
        return 0;
    std::vector<ArcEntry> entries = read(0, 8 + (size_t)(table[6] | (table[7] << 8)) * 80, table) ? arc_entries(table.data(), table.size(), fileSize) : std::vector<ArcEntry>();
    const ArcEntry *m = arc_main_model(entries), *t = nullptr;
    for (const ArcEntry &e : entries)
        if (!t && e.type == kTexType && e.path == diffuse)
            t = &e;
    if (!m || !t || !read(m->offset, m->packed, packed) || !zlib_inflate(packed.data(), packed.size(), m->size, model) ||
        !read(t->offset, t->packed, packed) || !zlib_inflate(packed.data(), packed.size(), 0x18, head, true) || memcmp(head.data(), "TEX\0", 4))
        return 0;
    uint32_t format;
    memcpy(&format, head.data() + 0x14, 4);
    return source_id(model, head[0x0c] | (head[0x0d] << 8), head[0x0e] | (head[0x0f] << 8), format);
}
