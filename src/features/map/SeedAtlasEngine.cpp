// Only this file sees cubiomes; it includes no game header (cubiomes names a
// C enum Dimension, as the game names a class).
#include "features/map/SeedAtlasEngine.h"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <cmath>
#include <math.h>
#include <cstdlib>
#include <tuple>
// rng.h's global lerp would clash with std::lerp where <math.h> brings it in.
#define lerp cubiomes_lerp
extern "C" {
#include "finders.h"
#include "generator.h"
#include "util.h"
}
#undef lerp

namespace lamium::map::seeds {
namespace {
// cubiomes' structure types, in Structure's order.
constexpr std::array<int, structureCount> cubiomesTypes{
    Village, Desert_Pyramid, Jungle_Temple, Swamp_Hut, Igloo, Ocean_Ruin, Shipwreck, Monument, Mansion, Outpost,
    Ruined_Portal, Ancient_City, Trail_Ruins, Trial_Chambers, Ruined_Portal_N, Fortress, Bastion, End_City};
constexpr int version = MC_NEWEST;
// About 4 kB of biomes and a few marks each.
constexpr std::size_t cacheLimit = 1024, queueLimit = 256;

using Key = std::tuple<std::uint64_t, int, int, int, int>; // seed, dimension, level, rx, rz
struct Entry {
    RegionPtr region;
    std::uint64_t used = 0;
};
std::mutex mutex;
std::condition_variable wake;
std::map<Key, Entry> cache;
std::deque<Key> queue;
std::uint64_t clock = 0;
bool running = false;
std::thread worker;

int cubiomesDimension(int dimension) { return dimension == 1 ? DIM_NETHER : dimension == 2 ? DIM_END : DIM_OVERWORLD; }
int floorDiv(int v, int b) { return v >= 0 ? v / b : -((-v + b - 1) / b); }

RegionPtr build(Generator& g, Key const& key) {
    auto [seed, dimension, level, rx, rz] = key;
    auto region = std::make_shared<Region>(Region{seed, dimension, level, rx, rz, {}, {}});
    int const size = levelBlocks(level), x0 = rx * size, z0 = rz * size, every = 1 << level;
    Range r{};
    r.scale = biomeStep;
    r.x = x0 / biomeStep;
    r.z = z0 / biomeStep;
    r.sx = biomeCells;
    r.sz = biomeCells;
    r.y = 64 / biomeStep;
    r.sy = 1;
    if (level > 0) {
        // One sample per cell, each `every` biome cells apart.
        region->biomes.resize(static_cast<std::size_t>(biomeCells * biomeCells));
        for (int cz = 0; cz < biomeCells; ++cz)
            for (int cx = 0; cx < biomeCells; ++cx) {
                int x = r.x + cx * every, z = r.z + cz * every, y = r.y;
                if (dimension == 0) {
                    float height = 64;
                    if (mapApproxHeight(&height, nullptr, &g, nullptr, x, z, 1, 1) == 0)
                        y = std::max(static_cast<int>(std::floor(height)), 63) / biomeStep;
                }
                int id = getBiomeAt(&g, biomeStep, x, y, z);
                region->biomes[static_cast<std::size_t>(cz * biomeCells + cx)] = static_cast<std::uint8_t>(std::clamp(id, 0, 255));
            }
    } else if (dimension == 0) {
        // The Overworld's biome at its surface, as the game names the biome
        // where one stands: 1.18 biomes change with height (caves, peaks).
        // Water stands at sea level.
        std::vector<float> heights(static_cast<std::size_t>(biomeCells * biomeCells));
        if (mapApproxHeight(heights.data(), nullptr, &g, nullptr, r.x, r.z, biomeCells, biomeCells) == 0) {
            region->biomes.resize(heights.size());
            for (int cz = 0; cz < biomeCells; ++cz)
                for (int cx = 0; cx < biomeCells; ++cx) {
                    auto i = static_cast<std::size_t>(cz * biomeCells + cx);
                    int y = std::max(static_cast<int>(std::floor(heights[i])), 63);
                    int id = getBiomeAt(&g, biomeStep, r.x + cx, y / biomeStep, r.z + cz);
                    region->biomes[i] = static_cast<std::uint8_t>(std::clamp(id, 0, 255));
                }
        }
    } else if (int* cells = allocCache(&g, r)) {
        if (genBiomes(&g, cells, r) == 0) {
            region->biomes.resize(static_cast<std::size_t>(biomeCells * biomeCells));
            for (std::size_t i = 0; i < region->biomes.size(); ++i)
                region->biomes[i] = static_cast<std::uint8_t>(std::clamp(cells[i], 0, 255));
        }
        free(cells);
    }
    for (std::size_t i = 0; i < structureCount && level <= structureLevels; ++i) {
        if (structureDimensions[i] != dimension) continue;
        StructureConfig config{};
        if (!getStructureConfig(cubiomesTypes[i], version, &config) || config.regionSize <= 0) continue;
        int const span = config.regionSize * 16;
        for (int sz = floorDiv(z0, span); sz <= floorDiv(z0 + size - 1, span); ++sz)
            for (int sx = floorDiv(x0, span); sx <= floorDiv(x0 + size - 1, span); ++sx) {
                Pos pos{};
                if (!getStructurePos(cubiomesTypes[i], version, seed, sx, sz, &pos)) continue;
                if (pos.x < x0 || pos.x >= x0 + size || pos.z < z0 || pos.z >= z0 + size) continue;
                if (!isViableStructurePos(cubiomesTypes[i], &g, pos.x, pos.z, 0)) continue;
                region->marks.push_back({pos.x, pos.z, static_cast<Structure>(i)});
            }
    }
    return region;
}

void run() {
    Generator g{};
    std::optional<std::pair<std::uint64_t, int>> applied;
    std::unique_lock lock(mutex);
    while (true) {
        wake.wait(lock, [] { return !running || !queue.empty(); });
        if (!running) return;
        Key key = queue.back();
        queue.pop_back();
        if (cache.contains(key)) continue;
        lock.unlock();
        RegionPtr region;
        try {
            auto [seed, dimension, level, rx, rz] = key;
            if (applied != std::pair{seed, dimension}) {
                setupGenerator(&g, version, 0);
                applySeed(&g, cubiomesDimension(dimension), seed);
                applied = std::pair{seed, dimension};
            }
            region = build(g, key);
        } catch (...) {}
        lock.lock();
        if (!region) continue;
        cache[key] = {region, ++clock};
        if (cache.size() > cacheLimit) {
            auto oldest = std::min_element(cache.begin(), cache.end(), [](auto const& a, auto const& b) { return a.second.used < b.second.used; });
            cache.erase(oldest);
        }
    }
}

void ask(Key const& key) {
    if (std::find(queue.begin(), queue.end(), key) != queue.end()) return;
    queue.push_back(key);
    if (queue.size() > queueLimit) queue.pop_front();
}
} // namespace

void start() {
    std::lock_guard lock(mutex);
    if (running) return;
    running = true;
    worker = std::thread(run);
}

void stop() {
    {
        std::lock_guard lock(mutex);
        if (!running) return;
        running = false;
    }
    wake.notify_all();
    if (worker.joinable()) worker.join();
    std::lock_guard lock(mutex);
    cache.clear();
    queue.clear();
}

void regions(std::uint64_t seed, int dimension, int level, int rx0, int rx1, int rz0, int rz1, std::vector<RegionPtr>& out) {
    out.clear();
    bool asked = false;
    {
        std::lock_guard lock(mutex);
        if (!running) return;
        // Center last, so the worker (latest first) does the middle first.
        int const cx = (rx0 + rx1) / 2, cz = (rz0 + rz1) / 2;
        std::vector<Key> missing;
        for (int rz = rz0; rz <= rz1; ++rz)
            for (int rx = rx0; rx <= rx1; ++rx) {
                Key key{seed, dimension, level, rx, rz};
                if (auto it = cache.find(key); it != cache.end()) {
                    it->second.used = ++clock;
                    out.push_back(it->second.region);
                } else missing.push_back(key);
            }
        std::sort(missing.begin(), missing.end(), [&](Key const& a, Key const& b) {
            auto d = [&](Key const& k) { return std::max(std::abs(std::get<3>(k) - cx), std::abs(std::get<4>(k) - cz)); };
            return d(a) > d(b);
        });
        for (auto const& key : missing) ask(key);
        asked = !missing.empty();
    }
    if (asked) wake.notify_one();
}

std::optional<int> biomeAt(std::uint64_t seed, int dimension, int x, int z) {
    std::vector<RegionPtr> one;
    int const rx = regionOf(x), rz = regionOf(z);
    regions(seed, dimension, 0, rx, rx, rz, rz, one);
    if (one.empty() || one.front()->biomes.empty()) return std::nullopt;
    int const cx = (x - rx * regionBlocks) / biomeStep, cz = (z - rz * regionBlocks) / biomeStep;
    return one.front()->biomes[static_cast<std::size_t>(cz * biomeCells + cx)];
}

std::uint32_t biomeColor(int id) {
    static auto const table = [] {
        std::array<std::array<unsigned char, 3>, 256> colors{};
        initBiomeColors(reinterpret_cast<unsigned char(*)[3]>(colors.data()));
        return colors;
    }();
    auto const& c = table[static_cast<std::size_t>(id & 255)];
    return 0xff000000u | static_cast<std::uint32_t>(c[2]) << 16 | static_cast<std::uint32_t>(c[1]) << 8 | c[0];
}

std::string biomeName(int id) {
    char const* raw = biome2str(version, id);
    std::string name = raw ? raw : "?";
    std::replace(name.begin(), name.end(), '_', ' ');
    if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') name[0] = static_cast<char>(name[0] - 'a' + 'A');
    return name;
}
} // namespace lamium::map::seeds
