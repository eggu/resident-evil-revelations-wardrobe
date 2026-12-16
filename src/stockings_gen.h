// Generates one stocking's leg textures from the exported maps (tools/sheva_business_patterns.py) into files.
// Plain C++ and stdio, so the same code runs in the mod's worker thread and in tools/gen_host.cpp on the host.
#pragma once
#include <cstdio>
#include <functional>
#include <string>
#include "arc.h"
#include "stockings.h"
#include "parts.h"
#include "stockings_io.h"
#include "stocking_tiles.h"
#include "stocking_clothes.h"
#include "stocking_merge.h"
#include "stocking_skin.h"

struct StockingJob {
    std::string folder;                  // the _stockings folder
    std::string data;                    // its coordinate files' folder (stocking_skin::data_folder), empty: folder
    std::string material, pattern, cut;  // folders under patterns/ and cuts/; material or pattern may be empty, cut too
    int width = 0, height = 0;           // of the maps (all layers and the cut have one size)
    float materialGain = 1, patternGain = 1, denier = 40, gloss = 1, diffuseScale = 1;
    bool patternGround = false;          // the pattern's map includes its own ground fabric
    bool footless = false;               // stop at the ankle: foot_off.z multiplied into where the stocking is
    bool body = false;                   // a body's maps (tools/stocking_body.py): hemmed at the neck
    float sleeveCut = 1e9f;              // a body's sleeves end this far down the arm from the armhole (armpos.z, model
                                         // units: 0 sleeveless, below 0 into the shoulder); 1e9 at the wrists (wrist_hem.z)
    int neckline = 0;                    // a body's neckline (stocking_neckline.h; 0: at the neck's edge, neck_hem.z)
    float neckValue = 0;                 // its number (StockingSpec::neckValue)
    float neckExtra[stocking_neckline::kExtras] = {}; // its further numbers (StockingSpec::neckExtra)
    float hemSize = 0, hemDensity = 1;   // the hems' height (0: cuts.ini HemHeight) and opacity
    bool hands = false;                  // a body whose sleeves go on over the hands (their own job): no hem at the wrists
    bool glove = false;                  // the hands' job with sleeves short of the wrists: a glove hemmed at its wrist edge
                                         // (glove_hem.z), the sleeve's part of the data (armpos.z, where it has one: Excella's
                                         // forearm band and the body round her hands) cut at sleeveCut as the body's
    float gloveTop = stocking_glove::kNone; // gloves up the arm (a body with `hands` and its hands' job): their top along the
                                         // arm (armpos.z), the arm covered again from there, the hands whole without the
                                         // wrist's hem (stocking_glove.h; glove_top_of); kNone: the glove at the wrist
    float garterAt = 0;                  // the height a garter's band is centred at (stockings.ini [Legs] Garter), 0: the top
    float patternScale = 1, patternAngle = 0; // the pattern's tile laid larger/smaller and turned (library layers only)
    float patternStrength = 1;           // the pattern's opacity, scaled (StockingSpec::strength)
    bool partColours = false;            // the cut's band, straps and pieces in colours of their own (StockingSpec::parts)
    uint8_t parts[3][3] = {};
    std::map<std::string, float> cutValues; // the cut's numbers that replace its cuts.ini ones (library cuts only)
    uint8_t fabric[3] = {0, 0, 0}, motif[3] = {0, 0, 0};
    std::vector<uint8_t> source[3];      // the selected archive's diffuse, specular, normal TEX (a variant's own or the original's)
    std::vector<uint8_t> original[3];    // the game's archive's, which the data was made from, when source is another's
                                         // (and the hands', whose source is empty): used when the folder has no skin files
    std::vector<SkinPaint> skinPaint;   // paint under the fabric, on the worker
    float *reliefTop = nullptr;          // the base's and the pattern's relief tops (make_pattern): used when above 0, else
                                         // filled in (the legs' job fills them, the feet's takes them)
    std::string out;                     // folder for bm.tex, mm.tex and nm.tex (must exist)
    std::string lib;                     // the shared library (Wardrobe\_stockings_lib): with the folder's coord.z the
                                         // pattern and cut layers are made from it (stocking_tiles.h), else baked ones load
    // The gloves' own look (StockingSpec::gloveLook; a body's job with covered hands and its hands' job): drawn where
    // stocking_glove::look_share says, the job's look elsewhere. Off: the job's look everywhere.
    struct Look {
        std::string material, pattern;
        float materialGain = 1, patternGain = 1, denier = 40, gloss = 1, patternScale = 1, patternAngle = 0, patternStrength = 1;
        bool patternGround = false;
        uint8_t fabric[3] = {0, 0, 0}, motif[3] = {0, 0, 0};
    };
    bool gloveOwn = false;
    Look gloveLook;
    float *gloveRelief = nullptr;        // its relief tops, as reliefTop (the body's job fills them, the hands' takes them)
};
// A job's own look's fields, and a job with another look in their place.
inline StockingJob::Look job_look(const StockingJob &j) {
    StockingJob::Look l;
    l.material = j.material, l.pattern = j.pattern, l.materialGain = j.materialGain, l.patternGain = j.patternGain, l.denier = j.denier;
    l.gloss = j.gloss, l.patternScale = j.patternScale, l.patternAngle = j.patternAngle, l.patternStrength = j.patternStrength;
    l.patternGround = j.patternGround;
    memcpy(l.fabric, j.fabric, 3), memcpy(l.motif, j.motif, 3);
    return l;
}
inline StockingJob with_look(const StockingJob &j, const StockingJob::Look &l) {
    StockingJob o = j;
    o.material = l.material, o.pattern = l.pattern, o.materialGain = l.materialGain, o.patternGain = l.patternGain, o.denier = l.denier;
    o.gloss = l.gloss, o.patternScale = l.patternScale, o.patternAngle = l.patternAngle, o.patternStrength = l.patternStrength;
    o.patternGround = l.patternGround;
    memcpy(o.fabric, l.fabric, 3), memcpy(o.motif, l.motif, 3);
    return o;
}

// The glove's top along the arm (stocking_glove::glove_top) for a spec's glove length on a body's coordinate folder
// `data` (its armpos.z and wrist_hem.z give the wrist's lowest edge): kNone (the glove at the wrist) when either is
// missing, so a look is made all the same.
inline float glove_top_of(const std::string &data, float length, float armLength, float sleeveCut, float hemSize) {
    if (!(length > 0) || !(sleeveCut < stocking_glove::kNone / 2))
        return stocking_glove::kNone;
    uint32_t head[3];
    std::vector<uint8_t> arm, wrist;
    if (!stocking_gen::read_packed(data + "/armpos.z", 1, head, arm) || !stocking_gen::read_packed(data + "/wrist_hem.z", 1, head, wrist) ||
        arm.size() != wrist.size() * 2)
        return stocking_glove::kNone;
    return stocking_glove::glove_top(length, armLength, stocking_glove::wrist_low(arm.data(), wrist.data(), wrist.size()), sleeveCut, hemSize);
}

// A body's own neckline (stocking_neckline.h) on its data: `keep` the fabric's share per texel (its edge `soft` model
// units wide, as a cut's), its edge's hem merged into `hemAt` as the nearest edge's (an edge it cuts away loses its
// hem: the hem layer does not look at `keep`). Two passes over the coordinate map: the landmarks, then the cut. False
// when a map is missing or the landmarks are not found. `hemHeight`: the hems' (a camisole's straps hem all across).
inline bool neckline_cut(const StockingJob &j, const std::string &data, const stocking_tiles::Coords &coords, float soft, float hemHeight,
                         std::vector<uint8_t> &hemAt, std::vector<uint8_t> &keep) {
    namespace nl = stocking_neckline;
    size_t texels = (size_t)coords.width * coords.height;
    uint32_t head[3];
    std::vector<uint8_t> arm, neck;
    if (!stocking_gen::read_packed(data + "/armpos.z", 1, head, arm) || arm.size() != texels * 2)
        return false;
    if (j.neckline == nl::Halter && !(stocking_gen::read_packed(data + "/neck_hem.z", 1, head, neck) && neck.size() == texels))
        return false;
    auto armed = [&](size_t i) { return (arm[i * 2] | arm[i * 2 + 1]) != 0; };
    auto along = [&](size_t i) { return (arm[i * 2] | arm[i * 2 + 1] << 8) / 256.0f - 32; };
    float minAlong = 0;
    for (size_t i = 0; i < texels; i++)
        if (armed(i))
            minAlong = std::min(minAlong, along(i));
    std::vector<float> ring, front;
    nl::NeckEdge edge;
    nl::StrapLine straps; // a camisole's
    bool cami = j.neckline == nl::Cami;
    stocking_tiles::CoordRow row;
    stocking_tiles::CoordReader first(coords);
    for (int y = 0; y < coords.height; y++) {
        if (!first.row(y, row))
            return false;
        for (int x = 0; x < coords.width; x++) {
            size_t i = (size_t)y * coords.width + x;
            if (!armed(i) || row.mask[x] < 0.5f)
                continue;
            float a = along(i);
            if (nl::on_ring(a))
                ring.push_back(row.length[x]);
            if (nl::at_front_neck(a - minAlong, row.turn[x]))
                front.push_back(row.length[x]);
            if (cami && a < 0)
                straps.add(row.length[x], a - minAlong, row.turn[x]);
            if (!neck.empty() && neck[i]) // a halter's band: the neck's edge round the body, past neck_hem.z's range
                edge.add(row.turn[x], row.length[x], nl::hem_inside(neck[i]));
        }
    }
    stocking_tiles::Ini body; // just above the navel, measured on the model (tools/stocking_body.py BODIES navel)
    float navel = body.load(j.folder + "/stockings.ini") ? body.num("Body", "Navel", 0) : 0;
    nl::Marks m;
    if (!nl::marks(minAlong, ring, front, navel, m) || (!neck.empty() && !edge.finish()))
        return false;
    std::vector<float>().swap(ring), std::vector<float>().swap(front);
    if (cami)
        straps.finish(m.armX, m.pit);
    float inner = hemHeight > soft ? hemHeight - soft / 2 : hemHeight / 2; // inside a hem where it is whole
    keep.assign(texels, 255);
    if (hemAt.empty())
        hemAt.assign(texels, 0);
    stocking_tiles::CoordReader second(coords);
    for (int y = 0; y < coords.height; y++) {
        if (!second.row(y, row))
            return false;
        for (int x = 0; x < coords.width; x++) {
            size_t i = (size_t)y * coords.width + x;
            if (!armed(i) || row.mask[x] <= 0)
                continue;
            nl::Place p{row.length[x], along(i) + m.armX, row.turn[x], row.radius[x], neck.empty() || !neck[i] ? 100.0f : nl::hem_inside(neck[i])};
            if (edge.ready)
                p.neckFar = edge.edge(row.turn[x]) - row.length[x];
            if (straps.ready)
                p.strapX = straps.middle(row.length[x], row.turn[x]);
            float d = nl::distance(j.neckline, j.neckValue, p, m, j.neckExtra);
            keep[i] = stocking_tiles::q8(0.5f + d / soft);
            hemAt[i] = nl::hem_nearest(hemAt[i], cami ? nl::hem_distance(j.neckline, j.neckValue, p, m, j.neckExtra, inner) : d);
        }
    }
    return true;
}

// progress: 0..100. False when a file is missing or does not fit; files already written stay.
inline bool generate_stocking(const StockingJob &j, const std::function<void(int)> &progress) {
    using namespace stocking_gen;
    int width = j.width, height = j.height, w = width / 2, h = height / 2;
    size_t texels = (size_t)width * height;
    if (width < 8 || height < 8 || width % 8 || height % 8 || (j.material.empty() && j.pattern.empty()))
        return false;
    uint32_t head[3];
    // The gloves' own look: none of it on a body's data without gloves up the arm (the job's look alone), all of it on
    // hands' data without an arm (Sheva's hands: the glove's look alone); else both, mixed by look_share below.
    std::vector<uint8_t> gloveArm; // armpos.z, for look_share
    bool gloveOn = j.gloveOwn && !(j.body && !(j.gloveTop < stocking_glove::kNone / 2));
    if (gloveOn) {
        bool arm = !j.lib.empty() && read_packed((j.data.empty() ? j.folder : j.data) + "/armpos.z", 1, head, gloveArm) && gloveArm.size() == texels * 2;
        if (!arm)
            gloveArm.clear();
        if (!j.body && !arm) {
            StockingJob o = with_look(j, j.gloveLook);
            o.gloveOwn = false, o.reliefTop = j.gloveRelief;
            return generate_stocking(o, progress);
        }
    }
    std::vector<uint8_t> keep, solid, cutShade, cutGloss, cutNormal, strapShare, pieceShare, fabricBand;
    Maps fabric, pattern;
    const std::string &data = j.data.empty() ? j.folder : j.data; // the coordinate files
    stocking_skin::Skin s; // the skin files of the folder, else the game's textures (stocking_skin.h)
    if (!stocking_skin::load(j.folder, j.source, j.original, j.diffuseScale, width, height, s))
        return false;
    if (!stocking_skin::paint(s.skin, j.diffuseScale, j.skinPaint))
        return false;
    Rgb skin{s.skin.rgb.data(), s.skin.width, s.skin.height}, skinSpec{s.spec.rgb.data(), s.spec.width, s.spec.height};
    const std::vector<uint8_t> &skinNormal = s.normal, &referenceNormal = s.reference.empty() ? s.normal : s.reference;
    // The layers: made from the library and the costume's coordinate map when it has one (on the costume's own skin
    // normals, as the baked ones are), else, or when that fails, the baked maps of the folder.
    stocking_tiles::Coords coords;
    stocking_tiles::Ini patternsIni, cutsIni;
    bool tiled = !j.lib.empty() && coords.open(data + "/coord.z") && coords.width == width && coords.height == height &&
                 patternsIni.load(j.lib + "/patterns.ini") && cutsIni.load(j.lib + "/cuts.ini");
    if (tiled && cutsIni.has(j.cut)) // the look's own numbers stand in for the library's
        for (const auto &[key, value] : j.cutValues) {
            char text[32];
            snprintf(text, sizeof text, "%g", value);
            cutsIni.sections[j.cut][key] = text;
        }
    float materialGain = j.materialGain, patternGain = j.patternGain;
    bool patternGround = j.patternGround;
    // A body: its arms and torso (zone.z, 0 on the arms' coordinates) take repeats round as wide as the legs' ([Body] in
    // its stockings.ini)
    std::vector<uint8_t> zone;
    float zoneAround[2] = {1, 1};
    if (stocking_tiles::Ini body; tiled && body.load(j.folder + "/stockings.ini") && body.has("Body") &&
                                  read_packed(data + "/zone.z", 1, head, zone) && zone.size() == texels)
        zoneAround[0] = body.num("Body", "ArmAround", 1), zoneAround[1] = body.num("Body", "TorsoAround", 1);
    else
        zone.clear();
    // one layer of a look (its pattern laid by `scale` and `angle`, shaded by `relief`'s tops: StockingJob::reliefTop)
    auto layer = [&](const std::string &name, Maps &maps, float &gain, bool material, float scale, float angle, float *relief, bool &groundOut) {
        if (tiled && stocking_tiles::make_pattern(coords, j.lib, patternsIni, name, referenceNormal, maps, material ? 1 : scale,
                                                  material ? 0 : angle, zone.empty() ? nullptr : zone.data(),
                                                  zone.empty() ? nullptr : zoneAround, relief ? &relief[!material] : nullptr)) {
            bool ground = patternsIni.get(name, "Ground") == "1";
            gain = material || ground ? stocking_tiles::density_gain(maps.cover) : 1; // the bake's Gain
            if (!material)
                groundOut = ground;
            return true;
        }
        return maps.load(j.folder + "/patterns/" + name, texels);
    };
    if ((!j.material.empty() && !layer(j.material, fabric, materialGain, true, j.patternScale, j.patternAngle, j.reliefTop, patternGround)) ||
        (!j.pattern.empty() && !layer(j.pattern, pattern, patternGain, false, j.patternScale, j.patternAngle, j.reliefTop, patternGround)))
        return false;
    // The gloves' own look where it mixes with the job's (look_share, 0..255 a texel; empty: the job's look alone): its
    // layers too, shaded by the gloves' relief tops (the body's job fills them, the hands' takes them)
    std::vector<uint8_t> gloveShare;
    Maps fabric2, pattern2;
    const StockingJob::Look &gl = j.gloveLook;
    float materialGain2 = gl.materialGain, patternGain2 = gl.patternGain, ownRelief[2] = {0, 0};
    bool patternGround2 = gl.patternGround;
    if (gloveOn && tiled && (!gl.material.empty() || !gl.pattern.empty())) {
        float soft = cutsIni.num("Cuts", "Soft", 0.15f);
        gloveShare.assign(texels, 0);
        bool any = false;
        for (size_t i = 0; i < texels; i++) {
            unsigned a = gloveArm.empty() ? 0 : gloveArm[i * 2] | gloveArm[i * 2 + 1] << 8;
            gloveShare[i] = stocking_tiles::q8(stocking_glove::look_share(a != 0, a / 256.0f - 32, j.gloveTop, !j.body, soft));
            any = any || gloveShare[i];
        }
        float *relief = j.gloveRelief ? j.gloveRelief : ownRelief;
        if (!any)
            gloveShare.clear();
        else if ((!gl.material.empty() && !layer(gl.material, fabric2, materialGain2, true, gl.patternScale, gl.patternAngle, relief, patternGround2)) ||
                 (!gl.pattern.empty() && !layer(gl.pattern, pattern2, patternGain2, false, gl.patternScale, gl.patternAngle, relief, patternGround2)))
            return false;
    }
    std::vector<uint8_t>().swap(gloveArm);
    bool mixed = !gloveShare.empty();
    progress(3);
    // A footless stocking made from the library ends in a hem (foot_hem.z: the height above its lower edge), a body at
    // the neck (neck_hem.z: the distance from the texture's edge there), at the wrists with whole sleeves (wrist_hem.z;
    // none when the hands are covered too)
    // and where its sleeves end otherwise (armpos.z: where each texel is along the arm); a glove at its wrist edge.
    std::vector<uint8_t> hemAt, hem, armPos;
    bool wholeSleeves = j.sleeveCut >= 1e8f;
    bool necked = j.body && j.neckline > 0 && j.neckline < stocking_neckline::Kinds; // a neckline of its own: no hem at the neck's edge
    if ((j.footless || (j.body && !necked)) && tiled && !(read_packed(data + (j.body ? "/neck_hem.z" : "/foot_hem.z"), 1, head, hemAt) && hemAt.size() == texels))
        hemAt.clear();
    auto merge_hem = [&](const std::vector<uint8_t> &more) {
        if (hemAt.empty())
            hemAt.assign(texels, 0);
        for (size_t i = 0; i < texels; i++)
            hemAt[i] = std::max(hemAt[i], more[i]);
    };
    if (std::vector<uint8_t> wrists; j.body && wholeSleeves && !j.hands && tiled && read_packed(data + "/wrist_hem.z", 1, head, wrists) && wrists.size() == texels)
        merge_hem(wrists);
    auto along = [&](size_t i) { return (armPos[i * 2] | armPos[i * 2 + 1] << 8) / 256.0f - 32; }; // armpos.z's u16
    bool wristGlove = j.glove && j.gloveTop >= stocking_glove::kNone / 2; // a glove up the arm: whole past the wrist
    if (std::vector<uint8_t> edge; wristGlove && !(tiled && read_packed(data + "/glove_hem.z", 1, head, edge) && edge.size() == texels))
        return false;
    else if (wristGlove)
        merge_hem(edge);
    if ((j.body && !wholeSleeves) || j.glove) {
        if (!tiled || !read_packed(data + "/armpos.z", 1, head, armPos) || armPos.size() != texels * 2) {
            armPos.clear();
            if (j.body)
                return false;
        }
        std::vector<uint8_t> cut(armPos.empty() ? 0 : texels, 0); // (a glove alone: no sleeve on its data)
        for (size_t i = 0; i < cut.size(); i++) // the hem's place: inside the sleeve's end (and a glove's top), as foot_hem.z's
            if (armPos[i * 2] | armPos[i * 2 + 1]) {
                float in = stocking_glove::arm_inside(along(i), j.sleeveCut, j.gloveTop);
                if (in >= -0.5f && in <= 3.45f)
                    cut[i] = (uint8_t)std::lround(1 + (in + 0.5f) * 64);
            }
        if (!cut.empty())
            merge_hem(cut);
    }
    // A body's own neckline: where its fabric goes (multiplied into `keep` below) and its edge's hem, the nearest edge's
    std::vector<uint8_t> neckKeep;
    if (necked && !(tiled && neckline_cut(j, data, coords, cutsIni.num("Cuts", "Soft", 0.15f), j.hemSize > 0 ? j.hemSize : cutsIni.num("Cuts", "HemHeight", 0.8f),
                                          hemAt, neckKeep)))
        return false;
    // a glove up the arm is not the neckline's to cut (a halter's or a camisole's armholes): its fabric (joined to `keep`
    // below) and its top's hem again
    bool gloveUp = !armPos.empty() && j.gloveTop < stocking_glove::kNone / 2;
    if (gloveUp && !neckKeep.empty())
        for (size_t i = 0; i < texels; i++)
            if (armPos[i * 2] | armPos[i * 2 + 1])
                hemAt[i] = std::max(hemAt[i], stocking_neckline::hem_code(along(i) - j.gloveTop));
    bool cutting = !j.cut.empty();
    stocking_tiles::CutMaps made;
    std::vector<uint8_t> crotchAt; // places (or distances) from the crotch, for a crotchless cut (tools/stocking_mid.py)
    if (cutting && tiled && cutsIni.num(j.cut, "Crotch", 0) > 0 &&
        !(read_packed(data + "/crotch.z", 1, head, crotchAt) && (crotchAt.size() == texels || crotchAt.size() == texels * 6)))
        crotchAt.clear();
    if (crotchAt.size() == texels * 6)
        stocking_tiles::crotch_places(crotchAt, width);
    stocking_tiles::CrotchShape openings; // the costume's openings (stockings.ini [Legs])
    if (stocking_tiles::Ini legs; !crotchAt.empty() && legs.load(j.folder + "/stockings.ini"))
        openings.read(legs);
    std::vector<uint8_t> levelAt; // both legs' mean heights, for the cut's level lines (tools/stocking_mid.py)
    if ((cutting || !hemAt.empty()) && tiled && !(read_packed(data + "/level.z", 1, head, levelAt) && levelAt.size() == texels * 2))
        levelAt.clear();
    if ((cutting || !hemAt.empty()) && tiled &&
        stocking_tiles::make_cut(coords, j.lib, cutsIni, j.cut, referenceNormal, made, hemAt.empty() ? nullptr : &hemAt, crotchAt.empty() ? nullptr : &crotchAt,
                                 levelAt.empty() ? nullptr : &levelAt, j.garterAt, openings, j.hemSize, j.hemDensity)) {
        std::vector<uint8_t>().swap(crotchAt); // up to 6 bytes a texel: freed before the layers are mixed
        keep.swap(made.keep), solid.swap(made.solid), cutShade.swap(made.shade), cutGloss.swap(made.gloss), cutNormal.swap(made.normal), hem.swap(made.hem);
        strapShare.swap(made.strap), pieceShare.swap(made.piece), fabricBand.swap(made.fabricBand);
        cutting = true;
    } else if (cutting) {
        std::string cut = j.folder + "/cuts/" + j.cut;
        if (!read_packed(cut + "/keep.z", 1, head, keep) || !read_packed(cut + "/solid.z", 1, head, solid) || !read_packed(cut + "/shade.z", 1, head, cutShade) ||
            !read_packed(cut + "/gloss.z", 1, head, cutGloss) || !read_packed(cut + "/nm.z", 1, head, cutNormal) || keep.size() != texels ||
            solid.size() != texels || cutShade.size() != texels || cutGloss.size() != texels / 4)
            return false;
    }
    if (j.footless) { // the ankle mask joins the cut's `keep` (or is it, for tights)
        std::vector<uint8_t> foot;
        if (!read_packed(data + "/foot_off.z", 1, head, foot) || foot.size() != texels)
            return false;
        if (!hemAt.empty() && !hem.empty()) // under a hem the stocking ends as sharply as a cut's
            for (size_t i = 0; i < texels; i++)
                if (hemAt[i])
                    foot[i] = stocking_tiles::q8(0.5f + stocking_tiles::hem_height(hemAt[i]) / cutsIni.num("Cuts", "Soft", 0.15f));
        if (keep.empty())
            keep.swap(foot);
        else
            for (size_t i = 0; i < texels; i++)
                keep[i] = (uint8_t)((keep[i] * foot[i] + 127) / 255);
    }
    // A body with its sleeves: a thin seam round each armhole (seam.z: 128 + the distance from it * 64), where the
    // torso's pattern and the arm's meet out of step, in the base's colour or the pattern's ([Body] Seam).
    if (stocking_tiles::Ini body; j.body && j.sleeveCut > 0.5f && tiled && body.load(j.folder + "/stockings.ini")) {
        std::vector<uint8_t> seam;
        if (read_packed(data + "/seam.z", 1, head, seam) && seam.size() == texels) {
            bool inPattern = body.get("Body", "Seam") == "pattern" && !pattern.cover.empty();
            float half = body.num("Body", "SeamWidth", 0.15f) / 2, soft = std::max(coords.texel, 1e-4f),
                  density = body.num("Body", "SeamDensity", 1); // a girdle line's (cuts.ini LineDensity)
            // the base's colour: the hem's layer (a cut's solid parts take the pattern's colour); a body always has one,
            // for its neck
            if (!inPattern && hem.empty())
                inPattern = !pattern.cover.empty();
            for (size_t i = 0; i < texels; i++)
                if (seam[i] && (inPattern || !hem.empty())) {
                    float d = std::fabs((seam[i] - 128) / 64.0f), line = density * std::clamp(0.5f + (half - d) / soft, 0.0f, 1.0f);
                    uint8_t &at = inPattern ? pattern.cover[i] : hem[i];
                    at = std::max(at, stocking_tiles::q8(line));
                    if (inPattern && !pattern2.cover.empty()) // (the gloves' look: on the arm far from the armhole)
                        pattern2.cover[i] = std::max(pattern2.cover[i], stocking_tiles::q8(line));
                }
        }
    }
    if (!armPos.empty()) { // the sleeves' (or the armholes') end and a glove's top, as sharp as a cut's under its hem
        std::vector<uint8_t> sleeve(texels, 255);
        float soft = cutsIni.num("Cuts", "Soft", 0.15f);
        for (size_t i = 0; i < texels; i++)
            if (armPos[i * 2] | armPos[i * 2 + 1])
                sleeve[i] = stocking_tiles::q8(0.5f + stocking_glove::arm_inside(along(i), j.sleeveCut, j.gloveTop) / soft);
        if (keep.empty())
            keep.swap(sleeve);
        else
            for (size_t i = 0; i < texels; i++)
                keep[i] = (uint8_t)((keep[i] * sleeve[i] + 127) / 255);
    }
    if (!neckKeep.empty()) {
        if (keep.empty())
            keep.swap(neckKeep);
        else
            for (size_t i = 0; i < texels; i++)
                keep[i] = (uint8_t)((keep[i] * neckKeep[i] + 127) / 255);
        float soft = cutsIni.num("Cuts", "Soft", 0.15f);
        for (size_t i = 0; gloveUp && i < texels; i++) // the glove's, whatever the neckline cut
            if (armPos[i * 2] | armPos[i * 2 + 1])
                keep[i] = std::max(keep[i], stocking_tiles::q8(0.5f + (along(i) - j.gloveTop) / soft));
    }
    // the variant's own clothes where the data's original had skin (a mod's larger top, its sandals' straps): no stocking
    if (!s.data.rgb.empty() && tiled) {
        std::vector<uint8_t> clothes = stocking_clothes::keep_off_clothes(Rgb{s.data.rgb.data(), s.data.width, s.data.height}, skin,
                                                                          coord_mask(coords), width, height);
        if (!clothes.empty() && keep.empty())
            keep.swap(clothes);
        else if (!clothes.empty())
            for (size_t i = 0; i < texels; i++)
                keep[i] = (uint8_t)((keep[i] * clothes[i] + 127) / 255);
    }
    bool masking = !keep.empty();
    progress(5);
    Look look;
    memcpy(look.fabric, j.fabric, 3), memcpy(look.motif, j.motif, 3);
    look.partColours = j.partColours, memcpy(look.parts, j.parts, sizeof look.parts);
    look_tables(j.denier, materialGain, patternGain, patternGround, look, j.patternStrength);
    if (tiled && !j.material.empty()) // the base's highlight (stocking_lib.py SpecWhite, Iridescent)
        look.specWhite = patternsIni.num(j.material, "SpecWhite", 0.4f), look.iridescent = patternsIni.get(j.material, "Iridescent") == "1";
    Look look2; // the gloves' own look, as the job's
    if (mixed) {
        memcpy(look2.fabric, gl.fabric, 3), memcpy(look2.motif, gl.motif, 3);
        look2.partColours = j.partColours, memcpy(look2.parts, j.parts, sizeof look2.parts);
        look_tables(gl.denier, materialGain2, patternGain2, patternGround2, look2, gl.patternStrength);
        if (!gl.material.empty())
            look2.specWhite = patternsIni.num(gl.material, "SpecWhite", 0.4f), look2.iridescent = patternsIni.get(gl.material, "Iridescent") == "1";
    }
    // a row of the job's look and one of the gloves' mixed into the first by the share (`step` 2: a half-size row, its
    // share the mean of the 2x2 texels under it, `stride` the share map's row)
    auto mix_rows = [&](uint8_t *out, const uint8_t *glove, const uint8_t *share, int pixels, int step, size_t stride) {
        for (int x = 0; x < pixels; x++) {
            int k = step == 1 ? share[x] : (share[x * 2] + share[x * 2 + 1] + share[stride + x * 2] + share[stride + x * 2 + 1] + 2) / 4;
            for (int i = 0; k && i < 3; i++)
                out[x * 3 + i] = (uint8_t)((out[x * 3 + i] * (255 - k) + glove[x * 3 + i] * k + 127) / 255);
        }
    };
    auto row = [&](const std::vector<uint8_t> &map, int y, int stride) { return map.empty() ? nullptr : &map[(size_t)y * stride]; };
    auto cut_row = [&](int y, int specularRow) {
        Cut c;
        if (masking)
            c.keep = &keep[(size_t)y * width];
        if (cutting)
            c.solid = &solid[(size_t)y * width], c.shade = &cutShade[(size_t)y * width], c.gloss = &cutGloss[(size_t)specularRow * w];
        if (cutting && look.partColours) {
            c.strap = row(strapShare, y, width), c.piece = row(pieceShare, y, width), c.fabricBand = row(fabricBand, y, width);
        }
        if (!hem.empty())
            c.hem = &hem[(size_t)y * width];
        return c;
    };

    // Diffuse: four rows at a time straight into DXT1 blocks; the half-size image for the smaller levels on the way.
    // Rows of blocks over a few threads (parallel_rows.h), each its own strip, in bands for the progress.
    const int bands = 8;
    std::vector<uint8_t> level0((size_t)(width / 4) * (height / 4) * 8), half((size_t)w * h * 3);
    parallel_bands(height / 4, bands, [&](int by0, int by1) {
        std::vector<uint8_t> strip((size_t)width * 4 * 3), glove(mixed ? (size_t)width * 3 : 0);
        for (int y = by0 * 4; y < by1 * 4; y += 4) {
            for (int r = 0; r < 4; r++) {
                diffuse_row(skin, row(fabric.cover, y + r, width), row(fabric.shade, y + r, width), row(pattern.cover, y + r, width),
                            row(pattern.shade, y + r, width), look, cut_row(y + r, (y + r) / 2), y + r, width, height, &strip[(size_t)r * width * 3]);
                if (mixed) {
                    diffuse_row(skin, row(fabric2.cover, y + r, width), row(fabric2.shade, y + r, width), row(pattern2.cover, y + r, width),
                                row(pattern2.shade, y + r, width), look2, cut_row(y + r, (y + r) / 2), y + r, width, height, glove.data());
                    mix_rows(&strip[(size_t)r * width * 3], glove.data(), &gloveShare[(size_t)(y + r) * width], width, 1, 0);
                }
            }
            dxt1_blocks(strip.data(), width, 1, &level0[(size_t)(y / 4) * (width / 4) * 8]);
            for (int r = 0; r < 2; r++)
                for (int x = 0; x < w; x++)
                    for (int i = 0; i < 3; i++) {
                        const uint8_t *a = &strip[((size_t)(r * 2) * width + x * 2) * 3 + i], *b = a + (size_t)width * 3;
                        half[((size_t)(y / 2 + r) * w + x) * 3 + i] = (uint8_t)((a[0] + a[3] + b[0] + b[3] + 2) / 4);
                    }
        }
    }, [&](int by) { progress(5 + by * 4 * 50 / height); });
    const float diffuseScale[4] = {j.diffuseScale, j.diffuseScale, j.diffuseScale, 0};
    if (!write_all(j.out + "/bm.tex", tex_dxt1(width, height, 0x22, diffuseScale, level0, std::move(half), true)))
        return false;
    progress(60);

    // Specular, half the size.
    std::vector<uint8_t> image((size_t)w * h * 3);
    parallel_bands(h, bands / 2, [&](int y0, int y1) {
        std::vector<uint8_t> glove(mixed ? (size_t)w * 3 : 0);
        for (int y = y0; y < y1; y++) {
            specular_row(skinSpec, row(fabric.cover, y * 2, width), row(fabric.gloss, y, w), row(pattern.cover, y * 2, width), row(pattern.gloss, y, w),
                         width, look, cut_row(y * 2, y), j.gloss, y, w, h, &image[(size_t)y * w * 3]);
            if (mixed) {
                specular_row(skinSpec, row(fabric2.cover, y * 2, width), row(fabric2.gloss, y, w), row(pattern2.cover, y * 2, width),
                             row(pattern2.gloss, y, w), width, look2, cut_row(y * 2, y), gl.gloss, y, w, h, glove.data());
                mix_rows(&image[(size_t)y * w * 3], glove.data(), &gloveShare[(size_t)y * 2 * width], w, 2, width);
            }
        }
    }, [&](int y) { progress(60 + y * 25 / h); });
    level0.assign((size_t)(w / 4) * (h / 4) * 8, 0);
    parallel_rows(h / 4, 1, [&](int by0, int by1) { dxt1_blocks(&image[(size_t)by0 * 4 * w * 3], w, by1 - by0, &level0[(size_t)by0 * (w / 4) * 8]); });
    const float one[4] = {1, 1, 1, 1};
    if (!write_all(j.out + "/mm.tex", tex_dxt1(w, h, 0x02, one, level0, half_size(image, w, h), true)))
        return false;
    progress(88);

    // Normal map, mixed texel by texel: the skin's, the fabric's over it, the pattern's where its motif is, the
    // cut's where the leg is bare or under the trim (and the gloves' look's layers, mixed in by their share). All are
    // TEX files of one layout.
    const std::vector<uint8_t> *sources[6] = {&skinNormal, &fabric.normal, &pattern.normal, &cutNormal, &fabric2.normal, &pattern2.normal};
    if (skinNormal.size() < 0x2c)
        return false;
    uint32_t first;
    memcpy(&first, &skinNormal[0x28], 4);
    size_t blocks = (size_t)(width / 4) * (height / 4);
    for (const std::vector<uint8_t> *n : sources)
        if (!n->empty() && (n->size() != skinNormal.size() || memcmp(&(*n)[8], &skinNormal[8], 8) || n->size() < first + blocks * 16))
            return false;
    if ((skinNormal[0x0c] | (skinNormal[0x0d] << 8)) != width || (skinNormal[0x0e] | (skinNormal[0x0f] << 8)) != height)
        return false;
    std::vector<uint8_t> normal(skinNormal.begin(), skinNormal.begin() + first), halfXy((size_t)w * h * 2);
    normal.reserve(skinNormal.size());
    normal.resize(first + blocks * 16); // the first level, written in place by rows of blocks over a few threads
    parallel_bands(height / 4, bands, [&](int by0, int by1) {
    uint8_t x[6][16], y[6][16], ox[16], oy[16];
    for (int by = by0; by < by1; by++) {
        for (int bx = 0; bx < width / 4; bx++) {
            size_t at = first + ((size_t)by * (width / 4) + bx) * 16;
            for (int i = 0; i < 6; i++)
                if (!sources[i]->empty())
                    nm_decode_block(&(*sources[i])[at], x[i], y[i]);
            if(s.relative) {
                uint8_t rx[16],ry[16];nm_decode_block(referenceNormal.data()+at,rx,ry);
                for(int i=1;i<6;i++) if(!sources[i]->empty()) for(int k=0;k<16;k++) {
                    x[i][k]=(uint8_t)std::clamp((int)x[i][k]+x[0][k]-rx[k],0,255);
                    y[i][k]=(uint8_t)std::clamp((int)y[i][k]+y[0][k]-ry[k],0,255);
                }
            }
            for (int t = 0; t < 16; t++) {
                size_t texel = (size_t)(by * 4 + t / 4) * width + bx * 4 + t % 4;
                float kept = masking ? keep[texel] / 255.0f : 1;
                // one look's: its fabric's (source f) and pattern's (f + 1) normals over the skin's, the cut's over them
                auto mixture = [&](int f, const Maps &fab, const Maps &pat, const Look &lk, float &nx, float &ny) {
                    nx = x[0][t], ny = y[0][t];
                    if (!fab.normal.empty())
                        nx += (x[f][t] - nx) * kept, ny += (y[f][t] - ny) * kept;
                    if (!pat.normal.empty()) {
                        float share = lk.patternAlpha[pat.cover[texel]] / 255.0f * kept;
                        nx += (x[f + 1][t] - nx) * share, ny += (y[f + 1][t] - ny) * share;
                    }
                    if (cutting) {
                        float trim = std::max(solid[texel], hem.empty() ? (uint8_t)0 : hem[texel]) / 255.0f, share = trim > 1 - kept ? trim : 1 - kept;
                        nx += (x[3][t] - nx) * share, ny += (y[3][t] - ny) * share;
                    }
                };
                float nx, ny;
                mixture(1, fabric, pattern, look, nx, ny);
                if (mixed && gloveShare[texel]) { // the gloves' look's, by its share
                    float gx, gy, k = gloveShare[texel] / 255.0f;
                    mixture(4, fabric2, pattern2, look2, gx, gy);
                    nx += (gx - nx) * k, ny += (gy - ny) * k;
                }
                ox[t] = (uint8_t)(nx + 0.5f), oy[t] = (uint8_t)(ny + 0.5f);
            }
            nm_encode_block(ox, oy, &normal[at]);
            for (int t = 0; t < 4; t++) { // the 2x2 means, for the smaller levels
                int a = (t / 2) * 8 + (t % 2) * 2;
                size_t to = ((size_t)(by * 2 + t / 2) * w + bx * 2 + t % 2) * 2;
                halfXy[to] = (uint8_t)((ox[a] + ox[a + 1] + ox[a + 4] + ox[a + 5] + 2) / 4);
                halfXy[to + 1] = (uint8_t)((oy[a] + oy[a + 1] + oy[a + 4] + oy[a + 5] + 2) / 4);
            }
        }
    }
    }, [&](int by) { progress(88 + by * 10 / (height / 4)); });
    for (int lw = w, lh = h; normal.size() < skinNormal.size(); lw = lw > 1 ? lw / 2 : 1, lh = lh > 1 ? lh / 2 : 1) {
        nm_level(halfXy, lw, lh, normal, true);
        if (lw == 1 && lh == 1)
            break;
        halfXy = half_xy(halfXy, lw, lh);
    }
    if (normal.size() != skinNormal.size() || !write_all(j.out + "/nm.tex", normal))
        return false;
    progress(100);
    return true;
}
