#include "features/map/OreAtlas.h"

void check(bool, char const*);

void oreAtlasTests() {
    using namespace lamium::map::ores;
    check(oreOf("minecraft:deepslate_diamond_ore") == Ore::Diamond && oreOf("minecraft:lit_deepslate_redstone_ore") == Ore::Redstone
              && oreOf("minecraft:lit_redstone_ore") == Ore::Redstone && oreOf("minecraft:ancient_debris") == Ore::AncientDebris
              && oreOf("minecraft:quartz_ore") == Ore::Quartz && oreOf("minecraft:nether_gold_ore") == Ore::NetherGold,
          "every ore name, deepslate and lit included, names its ore");
    check(!oreOf("minecraft:stone") && !oreOf("minecraft:deepslate") && !oreOf("minecraft:fake_ore") && !oreOf("minecraft:raw_iron_block"),
          "other blocks are no ore");
    Cache cache;
    auto count = [&] { std::size_t n = 0; cache.each([&](Hit const&) { ++n; }); return n; };
    cache.put(0, 0, {{1, 10, 2, Ore::Diamond}, {3, 12, 4, Ore::Coal}}, false);
    auto revision = cache.revision();
    cache.change(1, 10, 2, std::nullopt);
    check(count() == 1 && cache.revision() != revision, "a mined ore leaves at once");
    revision = cache.revision();
    cache.change(-5, 20, -6, Ore::Emerald);
    check(count() == 1 && cache.revision() == revision, "a change in a chunk not scanned yet is left to its scan");
    cache.change(5, 20, 6, Ore::Emerald);
    cache.change(5, 20, 6, Ore::Emerald);
    check(count() == 2, "a placed ore joins once");
    cache.put(-1, -1, {{-3, 5, -3, Ore::Gold}}, true);
    check(cache.provisional(-1, -1) && !cache.provisional(0, 0), "a chunk scanned while arriving is provisional");
    cache.retain(4, 4, 3);
    check(!cache.has(0, 0) && !cache.has(-1, -1) && count() == 0, "walking away drops the far chunks");
}
