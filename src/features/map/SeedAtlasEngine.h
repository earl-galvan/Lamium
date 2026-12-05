#pragma once
#include "features/map/SeedAtlas.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// The seed atlas's generator (experimental): biomes and structure positions
// from cubiomes-bedrock, worked out on its own thread one 256-block region
// at a time and kept for reuse. Nothing here touches the game.
namespace lamium::map::seeds {
struct Mark {
    int x, z;
    Structure type;
};
struct Region {
    std::uint64_t seed;
    int dimension, level, rx, rz; // rx, rz in regions of this level
    std::vector<std::uint8_t> biomes; // biomeCells x biomeCells ids, row by row (z), empty when it failed
    std::vector<Mark> marks;
};
using RegionPtr = std::shared_ptr<Region const>;

void start();
void stop();
// The regions of the square [rx0, rx1] x [rz0, rz1] (region numbers) that are
// ready, into `out`; the others are queued, the latest asked first. Any thread.
void regions(std::uint64_t seed, int dimension, int level, int rx0, int rx1, int rz0, int rz1, std::vector<RegionPtr>& out);
// The biome at a block if its region is ready (it is queued otherwise).
std::optional<int> biomeAt(std::uint64_t seed, int dimension, int x, int z);
// A biome's map color (packed as map::packColor) and its name ("Dark forest").
std::uint32_t biomeColor(int id);
std::string biomeName(int id);
} // namespace lamium::map::seeds
