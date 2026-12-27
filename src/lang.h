// The panel's language ([Panel] Language: en, ko or auto = the Windows language). T(english, korean) picks a text;
// tr(english) looks its Korean up in lang.cpp and keeps the English when it has none (tests/test_lang.cpp checks that
// every text of the panel has one). say(english, name) is tr with one name put in at %s.
#pragma once
#include <string>
extern bool korean;     // the panel's text is Korean: the language asked for, and the font has Hangul
extern bool koreanFont; // set once the font is loaded
inline const char *T(const char *en, const char *ko) { return korean ? ko : en; }
const char *korean_text(const char *en); // nullptr without one
inline const char *tr(const char *en) {
    const char *ko = korean ? korean_text(en) : nullptr;
    return ko ? ko : en;
}
inline std::string say(const char *en, const std::string &name) {
    std::string out = tr(en);
    size_t at = out.find("%s");
    return at == std::string::npos ? out : out.replace(at, 2, name);
}
