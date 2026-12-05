#pragma once
// Ore atlas (fork, 2026-12-06): ore blocks read from chunks the client has
// received, drawn on the world map and the minimap. Only confirmed blocks:
// Bedrock places ores while it decorates a chunk, after its terrain, and no
// verified seed-only model exists, so nothing is predicted. Pure; the scan
// is OreAtlasScan.cpp.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace lamium::map::ores {

enum class Ore : std::uint8_t { Coal, Copper, Iron, Gold, Redstone, Lapis, Diamond, Emerald, Quartz, NetherGold, AncientDebris };
inline constexpr std::size_t oreCount = 11;
// Translation keys and waypoint palette colors (map::waypointColors), near each ore's own.
inline constexpr std::array<std::string_view, oreCount> oreKeys{
    "ore.coal", "ore.copper", "ore.iron", "ore.gold", "ore.redstone", "ore.lapis",
    "ore.diamond", "ore.emerald", "ore.quartz", "ore.netherGold", "ore.ancientDebris"};
inline constexpr std::array<int, oreCount> oreColors{11, 1, 9, 2, 0, 6, 5, 3, 10, 2, 8};

// The ore a block type name stands for; deepslate and lit (Bedrock's own
// type for glowing redstone ore) count as their ore.
inline std::optional<Ore> oreOf(std::string_view name) {
    if (name.starts_with("minecraft:")) name.remove_prefix(10);
    if (!name.ends_with("_ore") && name != "ancient_debris") return std::nullopt;
    if (name.starts_with("lit_")) name.remove_prefix(4);
    if (name.starts_with("deepslate_")) name.remove_prefix(10);
    static constexpr std::array<std::pair<std::string_view, Ore>, oreCount> names{{
        {"coal_ore", Ore::Coal}, {"copper_ore", Ore::Copper}, {"iron_ore", Ore::Iron}, {"gold_ore", Ore::Gold},
        {"redstone_ore", Ore::Redstone}, {"lapis_ore", Ore::Lapis}, {"diamond_ore", Ore::Diamond},
        {"emerald_ore", Ore::Emerald}, {"quartz_ore", Ore::Quartz}, {"nether_gold_ore", Ore::NetherGold},
        {"ancient_debris", Ore::AncientDebris}}};
    for (auto const& [n, ore] : names)
        if (n == name) return ore;
    return std::nullopt;
}

struct Hit {
    int x = 0, y = 0, z = 0;
    Ore ore = Ore::Coal;
    bool operator==(Hit const&) const = default;
};

// The scanned chunks of one dimension around the player. A chunk scanned
// while it may still be arriving is provisional: it is scanned once more.
class Cache {
public:
    bool has(int cx, int cz) const { return chunks.contains({cx, cz}); }
    bool provisional(int cx, int cz) const {
        auto found = chunks.find({cx, cz});
        return found != chunks.end() && found->second.provisional;
    }
    void put(int cx, int cz, std::vector<Hit> hits, bool provisional) {
        chunks[{cx, cz}] = {std::move(hits), provisional};
        ++revision_;
    }
    // Drops chunks farther than `radius` chunks (Chebyshev) from the center,
    // so one that comes back into range is scanned again as newly loaded.
    void retain(int cx, int cz, int radius) {
        auto removed = std::erase_if(chunks, [&](auto const& entry) {
            return std::max(std::abs(entry.first.first - cx), std::abs(entry.first.second - cz)) > radius;
        });
        if (removed) ++revision_;
    }
    // A block changed in a scanned chunk: its hits stay exact without a rescan.
    void change(int x, int y, int z, std::optional<Ore> ore) {
        auto found = chunks.find({x >> 4, z >> 4});
        if (found == chunks.end()) return; // Not scanned yet: its scan reads the block.
        auto& hits = found->second.hits;
        auto at = std::find_if(hits.begin(), hits.end(), [&](Hit const& h) { return h.x == x && h.y == y && h.z == z; });
        if (at != hits.end()) {
            if (ore && at->ore == *ore) return;
            hits.erase(at);
        } else if (!ore) {
            return;
        }
        if (ore) hits.push_back({x, y, z, *ore});
        ++revision_;
    }
    void clear() {
        if (chunks.empty()) return;
        chunks.clear();
        ++revision_;
    }
    template <class F> void each(F&& f) const {
        for (auto const& [key, chunk] : chunks)
            for (auto const& hit : chunk.hits) f(hit);
    }
    std::uint64_t revision() const { return revision_; }

private:
    struct Chunk {
        std::vector<Hit> hits;
        bool provisional = false;
    };
    std::map<std::pair<int, int>, Chunk> chunks;
    std::uint64_t revision_ = 1;
};

} // namespace lamium::map::ores
