// What figures.cpp and figures_lights.cpp share. All under `lock` but brightness (read on the loader thread) and
// lightsPending (render thread).
#pragma once
#include <windows.h>
#include <map>
#include <string>
#include <vector>
#include "mod.h"
#include "figure_light.h"

static const int kBrightnessMin = 30, kBrightnessStep = 5;
extern CRITICAL_SECTION lock;
extern volatile LONG brightness; // percent of the figure lights
extern figure_light::Lights lightSettings; // [Figure lights] in the INI, by light name
extern std::map<std::string, std::map<std::string, figure_light::Base>> lightBases; // figure -> where each light is
extern std::map<std::string, uint32_t> litGroups; // figure -> its characters' light groups (figure_light::lit_group)
extern std::map<std::string, std::pair<figure_light::Lights, float>> madeWith; // figure -> the lights and level its archive was made with
extern bool lightsPending; // light settings changed since the figure was last made

void tab_row(const char *label); // figures.cpp: a row of the Figure tab's table
// figures_lights.cpp: the Figure tab's light rows
void light_presets();
void light_header();
void light_row(const std::string &name, const figure_light::Base &base);
std::vector<std::pair<std::string, figure_light::Base>> stage_lights(); // the stage lights bound now
