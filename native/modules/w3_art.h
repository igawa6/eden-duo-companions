// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: the map pictures, made from the player's own game files on the host's
// asset worker, and what each hub's map holds (its size, which tiles exist, its pins).
//
// Image keys (all "module:w3:..."):
//   ready                      1 x 1; reading it builds the index (the package preloads it)
//   base/<hub>                 the hub's whole map, BaseSide square: its base level's tiles
//   tile/<hub>/<L>/<x>/<y>     one tile at half size (512 x 512 from the game's 1024 x 1024)
//   icon/<PinType>             a pin's picture, cut from the world map screen's own atlas and
//                              centred in a square (map markers are drawn square)
// The base picture covers the hub's square [-S/2, S/2]^2, north up. Tile row 0 is the south edge.
#pragma once
#include "w3_files.h"
#include "w3_map.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace w3 {

inline constexpr std::uint32_t BaseSide = 2048; // the base picture's side (16 MiB RGBA, the cap)
inline constexpr int MaxLevel = 5;              // tile levels read: 0..5 (the game uses 0..4)

struct Rgba {
    std::uint32_t width{}, height{};
    std::vector<std::uint8_t> rgba;
};
/// Box-averages when shrinking, repeats pixels when growing.
Rgba Resize(const Rgba& img, std::uint32_t width, std::uint32_t height);

/// ASTC blocks (bw x bh texels, linear order) -> width x height RGBA8.
using AstcDecoder = std::function<bool(const std::uint8_t* blocks, std::size_t size,
                                       std::uint32_t width, std::uint32_t height, std::uint32_t bw,
                                       std::uint32_t bh, std::vector<std::uint8_t>& rgba)>;

struct HubArt {
    const Hub* hub{};
    double size{};                  // world units across (and down)
    int base_level{};               // the level composed into the base picture
    std::vector<int> detail_levels; // levels drawn as tiles over the base, coarse first
    std::vector<std::vector<bool>> present; // [level][y * 2^level + x]
    std::vector<Pin> pins;
    bool Has(int level, int x, int y) const;
};
struct Index {
    std::vector<HubArt> hubs;
    bool missing{}; // the settings or every map tile could not be read
    const HubArt* For(const Hub& hub) const;
};

/// content0..12, patch0 (later ones win), then Blood and Wine's add-on.
std::vector<std::string> DefaultCaches();

class Art {
public:
    explicit Art(Romfs romfs, const SwfPin& swf = WorldmapSwf,
                 std::vector<std::string> caches = DefaultCaches());
    void SetAstcDecoder(AstcDecoder decode);
    /// On the asset worker. nullopt when the key is unknown or the files cannot be read.
    std::optional<Rgba> LoadImage(std::string_view key);
    /// Null until the index is built (by the first LoadImage). Safe from any thread.
    const Index* Ready() const {
        return ready_.load(std::memory_order_acquire);
    }

private:
    const Index& Build();
    std::optional<Rgba> DecodeTile(const HubArt& hub, int level, int x, int y);
    std::optional<Rgba> Atlas(int atlas);

    Romfs romfs_;
    SwfPin swf_;
    std::vector<std::string> caches_;
    AstcDecoder decode_;
    std::mutex mutex_;
    std::unordered_map<std::string, TileEntry> tiles_;
    std::unique_ptr<Index> index_;
    std::atomic<const Index*> ready_{nullptr};
    std::optional<Rgba> atlas_[2];
    bool atlas_tried_[2]{};
};

} // namespace w3
