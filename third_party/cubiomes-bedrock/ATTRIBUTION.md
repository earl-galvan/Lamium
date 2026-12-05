# cubiomes-bedrock

Unmodified copy of <https://github.com/FragrantResult186/cubiomes-bedrock> at
commit `080d1f3332f5ff027a360fc781160c891865b92b` (2026-07-17), a Bedrock
port of Cubitect's cubiomes. MIT License, Copyright (c) 2020 Cubitect; the
text is in `LICENSE`. Left out: `tests.c`, `docs/`, `CMakeLists.txt`,
`makefile`. Its newest generation rules are Bedrock 26.40 (`MC_NEWEST`).

Lamium's Seed atlas (`src/features/map/SeedAtlasEngine.cpp`) calls it to
predict biomes and structure positions from a world seed. Nothing here is
Lamium code; Lamium's own code stays LGPL-3.0-only.
