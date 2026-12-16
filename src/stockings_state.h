// What stockings.cpp, stockings_cache.cpp and stockings_panel.cpp share: a costume's stockings layer and the
// generation job.
#pragma once
#include <windows.h>
#include <algorithm>
#include <string>
#include <vector>
#include "mod.h"
#include "stockings_gen.h"
#include "garments.h"

struct Layer {
    std::string character, costume, folder;   // folder: Wardrobe\<character>\<costume>\_stockings
    std::string diffuse, normal, specular;    // the game's texture names
    float diffuseScale = 0.6667f;
    std::string bodyDiffuse, bodyNormal, bodySpecular; // the body's (dataFolder\body\stockings.ini), empty without body data
    std::vector<std::string> bodyHide;        // decals over the body's skin the stocking hides ([Hide] in its stockings.ini)
    float bodyScale = 1;
    bool bodyShown = false;                   // the last put_on put the body's maps on (its status line; what the live
                                              // textures hold now is stockings.cpp skin_shown's)
    bool bodyFits = false;                    // the variant's model draws the body as its data has it
    std::string feetDiffuse, feetNormal, feetSpecular; // feet on another texture than the legs' (dataFolder\feet\stockings.ini,
    float feetScale = 1;                      // tools/stocking_feet.py: Tribal's on her skin), empty without feet data
    bool feetShown = false, feetFits = false; // as bodyShown and bodyFits
    std::vector<uint8_t> feetSource[3];       // the variant's own skin (diffuse, specular, normal TEX) the feet are made on
    std::vector<uint8_t> bodySource[3];       // and the body
    // The game's textures the costume's data was made from, when its folder has no skin files (stocking_skin.h) and the
    // skin drawn on is another's (a variant's): StockingJob::original. Empty for the game's own archive (the source is it).
    std::vector<uint8_t> original[3], bodyOriginal[3], feetOriginal[3];
    std::vector<uint8_t> handsOriginal[3];    // the hands' (drawn on: their source stays empty), empty with skin files
    bool handsSkin = false;                   // the hands' skin is there (their files, or the game's textures fit them)
    std::string bodyFolder, feetFolder;       // their data: the variant's own data's body\ and feet\, else the costume's
    bool bodyOwn = false, feetOwn = false;    // the data is the variant's own (made for its model), not the costume's
    std::string bodyOff, feetOff;             // why the costume's body/feet data does not fit the variant (panel), empty when it does
    std::string handsDiffuse, handsNormal, handsSpecular; // the hands a body stocking with whole sleeves may cover (dataFolder\hands
    float handsScale = 1;                     // \stockings.ini, tools/stocking_hands.py): Sheva's a texture of their own (Clubbin's
                                              // a diffuse map alone: no normal or specular name), Excella's the body's (merged)
    bool handsShown = false, handsFits = false; // as bodyShown and bodyFits (hands of their own)
    bool compatible = false, figureMode = false; // figureMode: on Excella's NPC body (the figure, story cutscenes)
    std::vector<uint8_t> npcModel;            // figureMode: the NPC body's model the maps are made for (uEm85Excella)
    bool legsOkay = false;                    // the prepared variant takes stockings
    std::string dataFolder;
    std::vector<std::pair<std::string, std::string>> packs; // a variant's archive (lower case) and the pack made from its legs
    std::string sourceFile, cacheKey, preparedFile, preparedStamp, patchedFile;
    std::string cachePrefix;                  // root\_cache\<cacheKey>: every patched archive made from the prepared variant
    std::vector<uint8_t> source[3];
    std::vector<std::string> materials, patterns, cuts;
    std::vector<std::string> glasses;         // textures of the glasses' materials, lens first (glasses::textures_for)
    bool glassesOnly = false;                 // no usable stockings data: the layer only hides the glasses (or clothes)
    bool hideGlasses = false;                 // state ([Glasses] in the INI)
    std::string modelPath;                    // the prepared variant's main model and its indices in each state (bit 0 the
    std::vector<uint16_t> modelIndices[4];    // glasses hidden, bit 1 the nails: nails.h; empty: not a state it has),
                                              // written into the live model when the state changes
    int liveModel = -1;                       // the state last settled on the live model (-1: not yet)
    IDirect3DTexture9 *liveModelSeen = nullptr; // the legs' texture then: another one is a load, settled again
    bool preparedNails = false;               // the redirected archive was prepared with the nails hidden (the spec's hands)
    bool handsSheenable = false;              // the prepared variant's hands have a diffuse map alone (hand_sheen.h)
    std::string handsSheen;                   // the hands' specular map the redirected archive adds (covered hands), else empty
    std::string glassesStatus;
    // Developer option ([Dev] HideClothes=1, clothes.cpp): the garments it can hide (garments.h; 0 when off), those
    // hidden ([Hide clothes] in the INI), and each garment's meshes' index ranges in the prepared model
    int clothes = 0, hideClothes = 0;
    std::vector<garments::Rule> clothesRules;
    std::vector<std::pair<size_t, size_t>> clothesRanges[3];
    std::string clothesStatus;
    std::string spec;                         // the state: what the legs should show, empty for none ([Stockings] in the INI)
    std::string shown;                        // the spec on the legs now
    std::string skinStamp, shownFolder, failed; // the wanted skin, live look folder and failed look folder
    IDirect3DTexture9 *installed = nullptr;   // the game's diffuse texture after the stockings were last put on
    StockingSpec edit;                        // the editor's values
    float editColour[3] = {0.08f, 0.08f, 0.09f}, editMotif[3] = {0.08f, 0.08f, 0.09f};
    bool twoColours = false;
    float bodyColour[3] = {0.08f, 0.08f, 0.09f}, bodyMotif[3] = {0.08f, 0.08f, 0.09f}; // the body's own look's
    bool bodyTwo = false;
    float gloveColour[3] = {0.08f, 0.08f, 0.09f}, gloveMotif[3] = {0.08f, 0.08f, 0.09f}; // the gloves' own look's
    bool gloveTwo = false;
    char status[160] = "";
};
extern std::vector<Layer> layers; // render thread
extern std::string libFolder;     // the shared library (tools/stocking_lib.py)

enum { JobIdle, JobRunning, JobDone, JobFailed };
struct Job {
    volatile LONG state = JobIdle, progress = 0;
    StockingJob work, body, feet, hands;      // body, feet, hands: made after the legs when their out is set (feet on the
                                              // skin, then merged into the body's maps when both are on: stocking_merge.h;
                                              // the hands so when on the body's texture: handsOnBody)
    bool handsOnBody = false;
    std::string layerKey;
    std::string legsKey, bodyKey;             // the parts' keys (stocking_reuse.h): copied from a look made before that has them
    std::vector<std::pair<std::string, std::string>> presetLooks; // the saved presets' looks as records (made before parts.ini)
    float reliefTop[2] = {0, 0};              // the legs' relief tops, the feet's too (StockingJob::reliefTop)
    float bodyRelief[2] = {0, 0};             // the body's, the hands' too (their finer texture's tile has other peaks)
    float gloveRelief[2] = {0, 0};            // the gloves' own look's: the body's arm's, the hands' too
    float gloveLength = 0, armLength = 0;     // gloves up the arm: the spec's g= and the body's [Body] ArmLength, from
                                              // which job_thread places their top (StockingJob::gloveTop) on the body's data
};
extern Job job;

inline std::string layer_key(const Layer &l) { return l.character + "/" + l.costume; }
inline std::string look_cache_key(const Layer &l) {
    return l.skinStamp.empty() ? l.cacheKey : l.cacheKey + "s" + stocking_spec_folder("", l.skinStamp).substr(1);
}
inline std::string spec_folder(const Layer &l, const std::string &spec) {
    return l.folder + "\\presets\\" + stocking_spec_folder(look_cache_key(l), spec);
}
inline bool has(const std::vector<std::string> &list, const std::string &name) { return std::find(list.begin(), list.end(), name) != list.end(); }
// stockings.cpp
bool tiled(const std::string &dataFolder);
bool foot_choice(const Layer &l);
bool body_choice(const Layer &l); // the variant's data has a body (dataFolder\body) made from the library
bool feet_choice(const Layer &l); // the variant's data has feet of their own (dataFolder\feet): footed or footless
bool hands_choice(const Layer &l); // the variant's body data has hands (dataFolder\hands): bare or covered with whole sleeves
bool glove_choice(const Layer &l); // and their data makes gloves: covered with shorter sleeves or none
void set_kind(Layer &l, const std::string &material, const std::string &pattern);
// The same for any look's fields (the body's own): a new base brings its own denier and gloss.
void set_kind(const Layer &l, const std::string &material, const std::string &pattern, std::string &toMaterial, std::string &toPattern,
              float &denier, float &gloss);
Layer *find_layer(const std::string &character, const std::string &costume); // a costume's stockings, not a glasses-only layer
void set_spec(Layer &l, const std::string &spec);
// clothes.cpp
void read_clothes(Layer &l); // the developer option's garments and state for the layer's costume (none when off)
// stockings_cache.cpp
void mark_used(const std::string &folder);
std::string clear_looks();
void prune_looks(const Layer &l);
std::vector<std::string> preset_specs(const Layer &l);
