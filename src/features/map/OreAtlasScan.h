#pragma once
#include "features/map/OreAtlas.h"
#include "settings/Settings.h"
#include <cstdint>
#include <vector>
class IClientInstance;
namespace lamium::map::ores {
// The ore atlas's game side: a scan of the chunks the client has received
// around the player, within a frame budget on the client thread (called from
// the play frame), and a block change listener that keeps scanned chunks
// exact, so a mined ore leaves the maps at once.
void start();
void stop();
void record(IClientInstance&, Settings::Map const&);
// The hits of `dimension` the filters let through, copied into `out` when
// anything changed since `revision` (then updated); false and `out` kept
// otherwise. Empty while the feature is off.
bool hits(int dimension, std::uint64_t& revision, std::vector<Hit>& out);
} // namespace lamium::map::ores
