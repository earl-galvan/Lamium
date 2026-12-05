#pragma once
#include <cstdint>
#include <optional>
class IClientInstance;
namespace lamium::map::seeds {
// The seed the atlas uses for the joined world: one the player entered for
// it, else the world's own when the game has it (singleplayer; a server sends
// none). Client thread.
std::optional<std::uint64_t> seed(IClientInstance&);
// Reads a seed number from the clipboard and keeps it for this world (saved
// beside its waypoints). The seed, or none when the clipboard holds no number.
std::optional<std::uint64_t> seedFromClipboard();
} // namespace lamium::map::seeds
