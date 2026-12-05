#include "features/map/OreAtlasScan.h"
#include "app/Runtime.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientJoinLevelEvent.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "ll/api/event/world/BlockChangedEvent.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/chunk/LevelChunk.h"
#include "mc/world/level/dimension/DimensionType.h"
#include "mc/world/level/material/Material.h"
#include <chrono>
#include <climits>
#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>

namespace lamium::map::ores {
namespace {
using Clock = std::chrono::steady_clock;
// About half a millisecond of the client thread per frame; one 16x16 layer is the smallest step.
constexpr auto budget = std::chrono::microseconds(500);
// A chunk found within this long of first being seen may still be arriving
// (terrain arriving is not told of as block changes): it is read once more after.
constexpr auto settleTime = std::chrono::seconds(10);
// Hits this close to the player are read again every frame, the net for a
// mined ore the change listener was not told of.
constexpr int recheckReach = 6;

std::mutex mutex;
Cache cache;
int dimension = INT_MIN;
bool enabled = false;
std::array<bool, oreCount> filter{};
std::uint64_t filterSerial = 0;
int scannedRadius = 0, scannedMinY = 0, scannedMaxY = 0;
struct Pending {
    bool active = false;
    int cx = 0, cz = 0, y = 0, maxY = 0;
    bool provisional = false;
    std::vector<Hit> hits;
} pending;
std::map<std::pair<int, int>, Clock::time_point> firstSeen, waitUntil;
ll::event::ListenerPtr changeListener, exitListener, joinListener;

void clearLocked() {
    cache.clear();
    pending = {};
    firstSeen.clear();
    waitUntil.clear();
}

bool standIn(Block const& block) {
    using Material = SharedTypes::v1_26_20::MaterialType;
    return block.getBlockType().mMaterial->mType == Material::ClientRequestPlaceholder;
}

// Starts the nearest chunk that is loaded and not scanned (or provisional and settled).
bool next(BlockSource& region, int pcx, int pcz, int radius, int minY, Clock::time_point now) {
    for (int ring = 0; ring <= radius; ++ring)
        for (int dx = -ring; dx <= ring; ++dx)
            for (int dz = -ring; dz <= ring; ++dz) {
                if (std::max(std::abs(dx), std::abs(dz)) != ring) continue;
                int cx = pcx + dx, cz = pcz + dz;
                std::pair key{cx, cz};
                if (auto wait = waitUntil.find(key); wait != waitUntil.end() && now < wait->second) continue;
                bool rescan = cache.provisional(cx, cz) && now - firstSeen[key] >= settleTime;
                if (cache.has(cx, cz) && !rescan) continue;
                if (!region.getChunkAt(BlockPos{cx * 16, minY, cz * 16})) continue;
                auto seen = firstSeen.try_emplace(key, now).first->second;
                pending = {true, cx, cz, minY, 0, now - seen < settleTime, {}};
                return true;
            }
    return false;
}
} // namespace

void record(IClientInstance& client, Settings::Map const& settings) {
    std::lock_guard lock(mutex);
    if (!settings.oreAtlas) {
        if (enabled) clearLocked();
        enabled = false;
        return;
    }
    try {
        auto* player = client.getLocalPlayer();
        if (!player) return;
        auto& region = player->getDimensionBlockSource();
        int const dim = static_cast<int>(player->getDimensionId());
        std::array<bool, oreCount> wanted{settings.oreCoal, settings.oreCopper, settings.oreIron, settings.oreGold,
                                          settings.oreRedstone, settings.oreLapis, settings.oreDiamond, settings.oreEmerald,
                                          settings.oreQuartz, settings.oreNetherGold, settings.oreAncientDebris};
        if (!enabled || wanted != filter) ++filterSerial;
        enabled = true;
        filter = wanted;
        if (dim != dimension || settings.oreRadius != scannedRadius || settings.oreMinY != scannedMinY
            || settings.oreMaxY != scannedMaxY) {
            clearLocked();
            dimension = dim;
            scannedRadius = settings.oreRadius;
            scannedMinY = settings.oreMinY;
            scannedMaxY = settings.oreMaxY;
        }
        int const minY = std::max<int>(settings.oreMinY, region.getMinHeight());
        int const maxY = std::min<int>(settings.oreMaxY, region.getMaxHeight() - 1);
        if (minY > maxY) return;
        auto const& feet = player->getPosition();
        int const px = static_cast<int>(std::floor(feet.x)), py = static_cast<int>(std::floor(feet.y)),
                  pz = static_cast<int>(std::floor(feet.z));
        int const pcx = px >> 4, pcz = pz >> 4, radius = (settings.oreRadius + 15) / 16;
        cache.retain(pcx, pcz, radius);
        std::erase_if(firstSeen, [&](auto const& e) { return std::max(std::abs(e.first.first - pcx), std::abs(e.first.second - pcz)) > radius; });
        std::erase_if(waitUntil, [&](auto const& e) { return std::max(std::abs(e.first.first - pcx), std::abs(e.first.second - pcz)) > radius; });
        if (pending.active && std::max(std::abs(pending.cx - pcx), std::abs(pending.cz - pcz)) > radius) pending = {};

        std::vector<Hit> near;
        cache.each([&](Hit const& h) {
            if (std::abs(h.x - px) <= recheckReach && std::abs(h.y - py) <= recheckReach && std::abs(h.z - pz) <= recheckReach)
                near.push_back(h);
        });
        for (auto const& h : near) {
            auto now = oreOf(region.getBlock(BlockPos{h.x, h.y, h.z}).getTypeName());
            if (now != h.ore) cache.change(h.x, h.y, h.z, now);
        }

        auto const start = Clock::now();
        while (Clock::now() - start < budget) {
            if (!pending.active && !next(region, pcx, pcz, radius, minY, start)) break;
            pending.maxY = maxY;
            bool waiting = false;
            for (int dz = 0; dz < 16 && !waiting; ++dz)
                for (int dx = 0; dx < 16; ++dx) {
                    int const x = pending.cx * 16 + dx, z = pending.cz * 16 + dz;
                    auto const& block = region.getBlock(BlockPos{x, pending.y, z});
                    if (standIn(block)) { waiting = true; break; }
                    if (auto ore = oreOf(block.getTypeName())) pending.hits.push_back({x, pending.y, z, *ore});
                }
            if (waiting) {
                // Blocks still arriving: this chunk again in a second.
                waitUntil[{pending.cx, pending.cz}] = start + std::chrono::seconds(1);
                pending = {};
                continue;
            }
            if (++pending.y > pending.maxY) {
                cache.put(pending.cx, pending.cz, std::move(pending.hits), pending.provisional);
                pending = {};
            }
        }
    } catch (...) {
        clearLocked(); // Fail open: nothing drawn, scanned again next frame.
    }
}

bool hits(int dim, std::uint64_t& revision, std::vector<Hit>& out) {
    std::lock_guard lock(mutex);
    std::uint64_t const now = enabled ? cache.revision() + (filterSerial << 40) : 0;
    if (revision == now + 1) return false;
    revision = now + 1;
    out.clear();
    if (!enabled || dim != dimension) return true;
    cache.each([&](Hit const& h) {
        if (filter[static_cast<std::size_t>(h.ore)]) out.push_back(h);
    });
    return true;
}

void start() {
    auto& bus = ll::event::EventBus::getInstance();
    // Every block source reports here (in singleplayer the server's too); a
    // change is applied the same way twice, so either one keeps the hits exact.
    changeListener = bus.emplaceListener<ll::event::world::BlockChangedEvent>([](ll::event::world::BlockChangedEvent& ev) {
        try {
            if (ev.layer() != 0) return;
            auto before = oreOf(ev.previousBlock().getTypeName());
            auto after = oreOf(ev.newBlock().getTypeName());
            if (!before && !after) return;
            int const dim = static_cast<int>(ev.blockSource().getDimensionId());
            auto const& pos = ev.pos();
            std::lock_guard lock(mutex);
            if (!enabled || dim != dimension) return;
            if (after && (pos.y < scannedMinY || pos.y > scannedMaxY)) after.reset();
            cache.change(pos.x, pos.y, pos.z, after);
        } catch (...) {}
    });
    auto reset = [](auto&) {
        std::lock_guard lock(mutex);
        clearLocked();
        dimension = INT_MIN;
    };
    exitListener = bus.emplaceListener<ll::event::ClientExitLevelEvent>(reset);
    joinListener = bus.emplaceListener<ll::event::ClientJoinLevelEvent>(reset);
    if (!changeListener || !exitListener || !joinListener) {
        stop();
        throw std::runtime_error("Could not subscribe the ore atlas to block changes and world changes");
    }
}

void stop() {
    for (auto* listener : {&changeListener, &exitListener, &joinListener})
        if (*listener) {
            ll::event::EventBus::getInstance().removeListener(*listener);
            listener->reset();
        }
    std::lock_guard lock(mutex);
    clearLocked();
    enabled = false;
    dimension = INT_MIN;
}
} // namespace lamium::map::ores
