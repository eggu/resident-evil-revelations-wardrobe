// Whether the figure the viewer shows carries a costume: the figure archive is one of the costume's own, or the figure
// wears it (composed: the costume's model under the figure's name, so a change of the costume's archive, such as its
// glasses, reaches it only when the figure loads again). Pure, for tests/test_glasses.cpp.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

// shown: the shown figure ("figNN"), empty when none; keys: the costume's archive keys; wears: the figure wears it.
inline bool figure_carries(const std::string &shown, const std::vector<std::string> &keys, bool wears) {
    return !shown.empty() && (wears || std::find(keys.begin(), keys.end(), shown + ".arc") != keys.end());
}
