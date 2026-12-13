// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
// FANTASY LIFE i: the area map art (decoded from the player's own IoStore) and the world -> picture transform.
#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

namespace FliMap {

// Picture coordinates of a world point, as fractions of the area texture (u right, v down):
//   u = u0 + dudx * X + dudy * Y,   v = v0 + dvdx * X + dvdy * Y
struct Xf {
    double u0{}, v0{}, dudx{}, dudy{}, dvdx{}, dvdy{};
    void Apply(double x, double y, double& u, double& v) const {
        u = u0 + dudx * x + dudy * y;
        v = v0 + dvdx * x + dvdy * y;
    }
};

// The transform of an area ("Map_000100"); false for an area whose transform is not known.
bool Find(const std::string& area, Xf& out);
// "Game/Content/Graphics/2D/UI/Map/Map_000100/Tex/tex_map000100_000000.uasset"; empty when `area` is not a Map_<digits> id
std::string TexturePath(const std::string& area);

// Research: walks every IoStore container once and logs, per area, its GDSMapMinimap sheet (with the minimap row names found
// in the package), whether the area texture exists and where. SurveyAreas() lists the area ids it found (empty until done).
void Survey(const EdenDsmodHostApi& host);
std::vector<std::string> SurveyAreas();

// The side of the picture handed to the host; the map widget's world box is 0..kSide on both axes.
constexpr int kSide = 1024;

class Art {
public:
    // Asset worker: decodes the area's texture and hands it to `sink` as a kSide x kSide picture (the whole texture, scaled).
    bool LoadMap(const EdenDsmodHostApi& host, const std::string& area, void* receiver, EdenDsmodImageSink sink);
    // Procedural sprites: "player", "dot0".."dot2"
    static bool LoadSprite(const std::string& name, void* receiver, EdenDsmodImageSink sink);
    // 0 not requested / loading, 1 decoded and handed over, 2 failed
    int Status(const std::string& area) const;
    long long LastMs() const;

private:
    mutable std::mutex mu;
    mutable std::map<std::string, int> status;
    mutable std::map<std::string, std::chrono::steady_clock::time_point> retry_at; // failed areas worth another try
    std::map<std::string, int> tries;
    long long last_ms{};
};

} // namespace FliMap
