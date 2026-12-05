#pragma once
#include "settings/Settings.h"
#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>

// The seed atlas's pure part (experimental): the structures it predicts, their
// settings and colors, and reading a seed the player typed or copied.
namespace lamium::map::seeds {
enum class Structure {
    Village, DesertPyramid, JungleTemple, SwampHut, Igloo, OceanRuin, Shipwreck, Monument, Mansion, Outpost,
    RuinedPortal, AncientCity, TrailRuins, TrialChambers, NetherPortal, Fortress, Bastion, EndCity
};
inline constexpr std::size_t structureCount = 18;
inline constexpr std::array<std::string_view, structureCount> structureKeys{
    "seed.village", "seed.desertPyramid", "seed.jungleTemple", "seed.swampHut", "seed.igloo", "seed.oceanRuin",
    "seed.shipwreck", "seed.monument", "seed.mansion", "seed.outpost", "seed.ruinedPortal", "seed.ancientCity",
    "seed.trailRuins", "seed.trialChambers", "seed.netherPortal", "seed.fortress", "seed.bastion", "seed.endCity"};
// The game's dimension number each is found in: 0 Overworld, 1 Nether, 2 End.
inline constexpr std::array<int, structureCount> structureDimensions{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 2};
// Waypoint palette indices (map::waypointColors).
inline constexpr std::array<int, structureCount> structureColors{2, 1, 4, 7, 10, 5, 11, 5, 8, 0, 9, 6, 1, 3, 9, 0, 11, 8};

inline std::array<bool, structureCount> structureFilter(Settings::Map const& m) {
    return {m.seedVillage, m.seedDesertPyramid, m.seedJungleTemple, m.seedSwampHut, m.seedIgloo, m.seedOceanRuin,
            m.seedShipwreck, m.seedMonument, m.seedMansion, m.seedOutpost, m.seedRuinedPortal, m.seedAncientCity,
            m.seedTrailRuins, m.seedTrialChambers, m.seedNetherPortal, m.seedFortress, m.seedBastion, m.seedEndCity};
}

// A seed as written: a whole number, signed or not, within 64 bits, spaces
// around it allowed. Text seeds are not read (the game turns them into a
// number the player can copy instead).
inline std::optional<std::uint64_t> parseSeed(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r' || text.front() == '\n')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n')) text.remove_suffix(1);
    if (text.empty()) return std::nullopt;
    auto const* end = text.data() + text.size();
    if (text.front() == '-') {
        std::int64_t value = 0;
        auto [p, error] = std::from_chars(text.data(), end, value);
        if (error != std::errc{} || p != end) return std::nullopt;
        return static_cast<std::uint64_t>(value);
    }
    std::uint64_t value = 0;
    auto [p, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || p != end) return std::nullopt;
    return value;
}

// The atlas works in squares of 256 blocks; a biome is kept per 4 blocks.
inline constexpr int regionBlocks = 256, biomeStep = 4, biomeCells = regionBlocks / biomeStep;
inline constexpr int regionOf(int block) { return block >= 0 ? block / regionBlocks : -((-block + regionBlocks - 1) / regionBlocks); }
// Zoomed out, a region of level L covers regionBlocks << L blocks with the same
// cells, so far views cost no more than near ones. Structures stop at
// structureLevels (a far region would test thousands of places).
inline constexpr int maxLevel = 7, structureLevels = 2;
inline constexpr int levelBlocks(int level) { return regionBlocks << level; }
inline constexpr int regionOf(int block, int level) {
    int const b = levelBlocks(level);
    return block >= 0 ? block / b : -((-block + b - 1) / b);
}
// The least level at which a span of `blocks` across both ways needs at most `limit` regions.
inline int levelFor(double blocksX, double blocksZ, int limit) {
    for (int level = 0; level < maxLevel; ++level) {
        double b = levelBlocks(level);
        if ((blocksX / b + 2) * (blocksZ / b + 2) <= limit) return level;
    }
    return maxLevel;
}
} // namespace lamium::map::seeds
