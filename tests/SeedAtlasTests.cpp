#include "features/map/SeedAtlas.h"
void check(bool, char const*);

void seedAtlasTests() {
    using namespace lamium::map::seeds;
    check(parseSeed("12345") == 12345u, "a seed number is read");
    check(parseSeed("  -1 \r\n") == ~0ull, "a negative seed keeps its 64 bits, spaces around it ignored");
    check(parseSeed("18446744073709551615") == ~0ull, "the largest unsigned seed is read");
    check(!parseSeed("") && !parseSeed("abc") && !parseSeed("12a") && !parseSeed("99999999999999999999"),
          "text, trailing letters and numbers past 64 bits are no seed");
    check(regionOf(0) == 0 && regionOf(255) == 0 && regionOf(256) == 1 && regionOf(-1) == -1 && regionOf(-256) == -1
              && regionOf(-257) == -2,
          "regions are 256 blocks, rounding down below zero");
    lamium::Settings::Map map;
    auto filter = structureFilter(map);
    bool all = true;
    for (bool on : filter) all = all && on;
    check(all && !map.seedAtlas, "every structure starts shown, the atlas itself off");
    map.seedFortress = false;
    check(!structureFilter(map)[static_cast<std::size_t>(Structure::Fortress)], "a structure's switch filters its own type");
}
