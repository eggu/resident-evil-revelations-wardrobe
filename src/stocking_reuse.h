// A look's parts made before: a new look whose legs (with their feet) or whose body (with its hands) are those of
// another look already made for the same variant copies that part's maps instead of making them again (changing only
// the body's own look leaves the legs as they were, and the other way round). Each made look keeps a record of its
// parts' keys (kPartsFile); the job (stockings.cpp job_thread) looks for a sibling folder with the same cache key
// ("v<version>-<variant>-") whose record has the part's key, and copies its files, or makes the part when any of them
// fails. The skin maps (stocking_merge.h) are merged again either way.
// A part's key is the spec (stocking_spec_format) of what its jobs are made from (stockings.cpp start_job): the legs and
// feet from the legs' look without the body's fields; the body and hands from the body's fields and the look on the
// body (its own, else the legs' material, pattern, colours, denier, gloss, scale, angle and strength, not their cut).
// Pure: tests/test_stocking_reuse.cpp.
#pragma once
#include <cstring>
#include <string>
#include <vector>
#include "stockings.h"
#include "stockings_io.h"

namespace stocking_reuse {
constexpr const char *kPartsFile = "parts.ini"; // in a look's folder, written when the whole look was made

// The legs' (and feet's) key. `footless`: whether the legs stop at the ankle as made (the spec's, where the costume
// offers it).
inline std::string legs_key(const StockingSpec &s, bool footless) {
    StockingSpec legs = s;
    StockingSpec plain;
    legs.body = plain.body, legs.armhole = plain.armhole, legs.sleeveLength = plain.sleeveLength, legs.hemSize = plain.hemSize;
    legs.hemDensity = plain.hemDensity, legs.hands = plain.hands, legs.bodyLook = plain.bodyLook, legs.footless = footless;
    legs.gloveLook = plain.gloveLook;
    legs.neckline = plain.neckline, legs.neckValue = plain.neckValue, legs.gloveLength = plain.gloveLength;
    memcpy(legs.neckExtra, plain.neckExtra, sizeof legs.neckExtra);
    return stocking_spec_format(legs);
}
// The body's (and hands') key; empty without a body. `hands`: whether the hands are covered as made (the spec's, where
// the costume's data can).
inline std::string body_key(const StockingSpec &s, bool hands) {
    if (!s.body)
        return "";
    StockingSpec body; // the fields the body's jobs take, the rest at their defaults
    body.body = s.body, body.armhole = s.armhole, body.sleeveLength = s.sleeveLength, body.hemSize = s.hemSize, body.hemDensity = s.hemDensity;
    body.hands = hands, body.neckline = s.neckline, body.neckValue = s.neckValue;
    memcpy(body.neckExtra, s.neckExtra, sizeof body.neckExtra);
    body.gloveLength = hands ? s.gloveLength : 0; // (written for gloves only: stocking_spec_format)
    if (hands) // the gloves' own look (written with the hands only)
        body.gloveLook = s.gloveLook;
    if (const auto &own = s.bodyLook; own.own) {
        body.material = own.material, body.pattern = own.pattern, body.denier = own.denier, body.gloss = own.gloss;
        body.scale = own.scale, body.angle = own.angle, body.strength = own.strength;
        memcpy(body.colour, own.colour, 3), memcpy(body.motif, own.motif, 3);
    } else {
        body.material = s.material, body.pattern = s.pattern, body.denier = s.denier, body.gloss = s.gloss;
        body.scale = s.scale, body.angle = s.angle, body.strength = s.strength;
        memcpy(body.colour, s.colour, 3), memcpy(body.motif, s.motif, 3);
    }
    return stocking_spec_format(body);
}

// The record: "Legs=<key>" and "Body=<key>" lines (a key is one line: specs have no line breaks).
inline std::string parts_format(const std::string &legs, const std::string &body) { return "Legs=" + legs + "\nBody=" + body + "\n"; }
inline bool parts_parse(const std::string &text, std::string &legs, std::string &body) {
    bool hasLegs = false, hasBody = false;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        std::string line = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? text.size() : end + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.compare(0, 5, "Legs=") == 0)
            legs = line.substr(5), hasLegs = true;
        else if (line.compare(0, 5, "Body=") == 0)
            body = line.substr(5), hasBody = true;
    }
    return hasLegs && hasBody;
}

// A made look to copy a part from: the first of `looks` (folder name, its record's text; in the presets folder) of
// the same cache key, not `self`, whose record has `key` for the part (legs: the legs' key, else the body's). Empty
// when none has it, or the key is empty.
inline std::string donor(const std::vector<std::pair<std::string, std::string>> &looks, const std::string &cacheKey, const std::string &self,
                         bool legs, const std::string &key) {
    if (key.empty() || cacheKey.empty())
        return "";
    for (const auto &[name, record] : looks) {
        std::string l, b;
        if (name != self && name.compare(0, cacheKey.size() + 1, cacheKey + "-") == 0 && parts_parse(record, l, b) && (legs ? l : b) == key)
            return name;
    }
    return "";
}
// The files of a part, relative to the look's folder: the legs' maps and the feet's when it has them; the body's and
// the hands' (of their own folder, merged into the skin or not) when it has them.
inline std::vector<std::string> part_files(bool legs, bool withSecond) {
    std::vector<std::string> folders = {legs ? "" : "body/"}, out;
    if (withSecond)
        folders.push_back(legs ? "feet/" : "hands/");
    for (const std::string &folder : folders)
        for (const char *map : {"bm.tex", "mm.tex", "nm.tex"})
            out.push_back(folder + map);
    return out;
}
// Copies the files (relative names) from one look's folder to another's, each whole under its name (write_all). False
// when one does not read or write: the part is made instead (its files then written over).
inline bool copy_part(const std::string &from, const std::string &to, const std::vector<std::string> &files) {
    std::vector<uint8_t> data;
    for (const std::string &file : files)
        if (!stocking_gen::read_all(from + "/" + file, data) || !stocking_gen::write_all(to + "/" + file, data))
            return false;
    return true;
}
} // namespace stocking_reuse
