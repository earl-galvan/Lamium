#include "features/map/SeedAtlasSeed.h"
#include "app/AtomicFile.h"
#include "app/Runtime.h"
#include "app/Desktop.h"
#include "features/map/SeedAtlas.h"
#include "features/map/WaypointSession.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/LevelSeed64.h"
#include <fstream>
#include <nlohmann/json.hpp>

namespace lamium::map::seeds {
namespace {
unsigned loadedWorld = 0;
std::optional<std::uint64_t> entered;
std::optional<std::pair<unsigned, std::uint64_t>> logged;

// Once per world and seed, so a wrong map can be traced to the seed it used.
std::optional<std::uint64_t> noted(std::optional<std::uint64_t> value, char const* source) {
    if (value && logged != std::pair{loadedWorld, *value}) {
        logged = std::pair{loadedWorld, *value};
        try {
            Runtime::instance().self().getLogger().info("Seed atlas: seed {} ({}), cubiomes-bedrock rules up to 26.40",
                                                        static_cast<std::int64_t>(*value), source);
        } catch (...) {}
    }
    return value;
}

void load() {
    auto place = waypoints::place();
    if (place.world == loadedWorld) return;
    loadedWorld = place.world;
    entered.reset();
    try {
        if (!place.seedFile) return;
        std::ifstream in(*place.seedFile);
        if (!in) return;
        auto document = nlohmann::json::parse(in);
        if (document.contains("seed") && document["seed"].is_string()) entered = parseSeed(document["seed"].get<std::string>());
    } catch (...) {}
}
} // namespace

std::optional<std::uint64_t> seed(IClientInstance& client) {
    load();
    if (entered) return noted(entered, "entered");
    try {
        auto* player = client.getLocalPlayer();
        if (!player) return std::nullopt;
        auto value = static_cast<std::uint64_t>(player->getLevel().getLevelSeed64().mValue);
        if (value) return noted(value, "from the world");
    } catch (...) {}
    return std::nullopt;
}

std::optional<std::uint64_t> seedFromClipboard() {
    load();
    auto value = parseSeed(clipboardText());
    if (!value) return std::nullopt;
    entered = value;
    // Kept for the session when the world has no file (or writing fails).
    try {
        if (auto file = waypoints::place().seedFile) {
            std::filesystem::create_directories(file->parent_path());
            nlohmann::json document{{"seed", std::to_string(static_cast<std::int64_t>(*value))}};
            writeFileReplacing(*file, document.dump(2), "seed atlas seed");
        }
    } catch (...) {}
    return value;
}
} // namespace lamium::map::seeds
