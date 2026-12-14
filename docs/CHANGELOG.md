# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added

- MIT licence.

## [0.2.0] - 2026-12-14

### Added

- Game window `blightfall` with SDL2, OpenGL 3.3, a 60 Hz logic step, and `--screenshot` (#63).
- Game textures from 4 recipes at start-up, with a loading bar (#64).
- Arena grid map, player movement, and wall collision in the game logic (#65, #66).
- Arena view with normal maps, a player lamp and fog, and mouse and keyboard control (#65, #66).
- Nests, creatures, a gun with a visible shot, a HUD, win and lose screens, and a restart key (#67, #68).
- Gun, nests, creatures that find a path to the player, win, and loss in the game logic (#67, #68).
- The release archive holds the game `blightfall`. The release workflow checks a screenshot from the archive (#69).

## [0.1.0] - 2026-12-13

### Added

- CMake scaffold, `blightgen --version`, smoke tests, and CI (#1).
- Release workflow, architecture document, and contribution guide (#1).
- Seeded PCG32 random number generator (#2).
- Square float image type and 8-bit PNG writer (#10).
- Value, Perlin, and simplex noise with seeds. Value and Perlin noise can tile (#11).
- Worley, fBm, ridged, and domain warp noise. All 4 can tile (#12).
- Blend and color ramp operators (#13).
- Blur operator with 3 box passes. It wraps at the edges (#32).
- Bricks and cells operators. Both tile (#14).
- Warp and normal-from-height operators. Both wrap at the edges (#15).
- JSON parser for ASCII recipes, with the line and column in each error (#16).
- JSON numbers as double. The locale has no effect (#35).
- Heightmap operator from fBm with domain warp. It tiles (#21).
- Biome map operator from height, slope, and moisture. It tiles (#39).
- Droplet hydraulic erosion operator. It wraps at the edges (#22).
- Recipe validation against an operator table, with the line, column, and node id in errors (#17).
- Graph evaluation with a seed for each node. It releases each image after its last use (#44).
- Operator table with the 7 noises for recipes (#18).
- The 7 texture operators in the operator table (#18).
- Command line that renders a recipe to PNG files: `blightgen <recipe.json> <seed> <size>` (#7).
- Recipes for stone and dirt. A test renders each recipe, and CI fails if a recipe gives no PNG (#19).
- Recipes for rust metal, brick wall, and blighted flesh (#20).
- Golden test. It compares the SHA-256 of each recipe PNG with `tests/golden.sha256` (#8).
- Heightmap, erosion, and biome map in the operator table, and the terrain recipe (#23).
