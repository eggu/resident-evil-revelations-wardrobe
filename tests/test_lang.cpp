// Every text the panel asks tr() or say() for has a Korean one with the same printf fields, and so have the names of the
// characters, costumes and sliders. Run from the project folder.
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <regex>
#include "../src/costumes.h"
#include "../src/lang.h"
#include "../src/names.h"
static int missing = 0;
static std::string fields(const std::string &s) {
    std::string out;
    static const std::regex field("%[0-9.]*(llu|lu|[a-z%])");
    for (std::sregex_iterator i(s.begin(), s.end(), field), end; i != end; ++i)
        out += i->str() + " ";
    return out;
}
static void check(const std::string &en) {
    const char *ko = korean_text(en.c_str());
    if (!ko || fields(en) != fields(ko))
        printf("no matching Korean: %s\n", en.c_str()), missing++;
}
static std::string unescape(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++)
        out += s[i] != '\\' ? s[i] : s[++i] == 'n' ? '\n' : s[i];
    return out;
}
int main() {
    const std::regex call("\\b(tr|say)\\(([^()\"]*\\? *)?\"(([^\"\\\\]|\\\\.)*)\"");
    int texts = 0;
    for (const char *name : {"panel", "presets", "tints", "parts", "cache", "body_shape"}) {
        std::ifstream f(std::string("src/") + name + ".cpp");
        const std::string s{std::istreambuf_iterator<char>(f), {}};
        assert(!s.empty());
        for (std::sregex_iterator i(s.begin(), s.end(), call), end; i != end; ++i, texts++)
            check(unescape((*i)[3]));
    }
    for (const char *id : kRevCostumes)
        check(costume_label(id));
    for (const RevCharacter &c : kRevCharacters)
        check(character_label(c.name));
    for (const char *name : {"bust", "waist", "hips", "thighs", "calves", "Parts", "Bikini parts", "Body shape (on)###bodyshape", "Body shape (off)###bodyshape"})
        check(name);
    assert(texts > 60 && !missing);
    korean = true;
    assert(say("Saved %s.", "a") == "a 저장함." && std::string(tr("no such text")) == "no such text");
    korean = false;
    assert(say("Saved %s.", "a") == "Saved a.");
    printf("test_lang passed (%d texts)\n", texts);
}
