# Architecture

`blightgen` is a command-line tool. It makes textures from JSON recipes.

## Status

These parts exist now:

- The CMake build, the smoke tests, and the workflows.
- The command line in `src/main.cpp`.
- The RNG, the image type, the PNG writer, and the JSON parser in `src/core/`.
- Value, Perlin, simplex, Worley, fBm, ridged, and domain warp noise in `src/noise/`.
- The blend, blur, color ramp, bricks, cells, warp, normal-from-height, heightmap, biome map, and erosion operators in `src/ops/`.
- The recipe validation and the graph evaluation in `src/graph/`.
- The stone, dirt, rust metal, brick wall, blighted flesh, and terrain recipes in `recipes/`.

The PR that adds a part also updates this section.

## Folders

| Folder | Job | Status |
|---|---|---|
| `src/main.cpp` | Command line | Exists |
| `src/core/` | Image type, RNG, PNG output, JSON parser | Exists |
| `src/noise/` | Noise functions | Exists |
| `src/ops/` | Operators | Exists |
| `src/graph/` | Recipe validation and graph evaluation | Exists |
| `src/game/world.*` | Game logic without SDL or OpenGL: arena map, movement, collision, combat, creatures, win, and loss | Exists |
| `recipes/` | JSON recipes. A material has the outputs `albedo` and `normal`. The terrain has `height`, `biome`, and `normal` | 6 recipes exist |
| `tests/` | Tests that `ctest` runs | Smoke, RNG, image, JSON, noise, operator, graph, and recipe tests exist |
| `third_party/` | Vendored headers | `stb_image_write.h` exists |
| `out/` | PNG output. The tool creates it, and Git ignores it | Exists |

## Usage

```sh
blightgen <recipe.json> <seed> <size>
blightgen --version
```

- `seed` is a whole number from 0 to 18446744073709551615. `size` is a whole number from 1 to 8192.
- The tool writes the PNG files to `out/` in the current folder. It prints each path on one line.
- `<recipe>` in a file name is the recipe file name without its folder and its extension.
- The tool writes no file if the recipe has an error.
- Each error goes to stderr.

| Exit code | Meaning |
|---|---|
| 0 | Success |
| 1 | Recipe error or I/O error |
| 2 | Usage error: wrong argument count, bad seed, or bad size |

## Data flow

```
recipe JSON -> graph -> operators -> PNG
```

1. The parser reads the recipe and makes a graph.
2. The graph runs the nodes in file order, on a single thread.
3. The graph releases each node image after its last use.
4. The tool writes one PNG for each output to `out/<recipe>_<seed>_<size>_<output>.png`.

## Recipe format

```json
{
  "nodes": [
    {"id": "base", "op": "<operator>", "in": [], "params": {}},
    {"id": "bumps", "op": "<operator>", "in": ["base"], "params": {}}
  ],
  "outputs": {"albedo": "base", "normal": "bumps"}
}
```

- A recipe has 1 to 256 nodes and 1 to 16 outputs. `in` and `params` are optional.
- An unknown key is an error.
- `id` is the unique name of the node.
- An `id` or an output name has 1 to 64 letters, digits, `_`, or `-`.
- `op` is the name of the operator.
- `in` lists the input nodes. A node refers only to earlier nodes, so a cycle is not possible.
- `params` holds the operator parameters.
- `outputs` maps an output name to a node `id`.

### Recipe operators

The operator table is in `src/graph/registry.cpp`. All parameters are optional, except `stops`.

| Operator | Inputs | Parameters: default, range |
|---|---|---|
| `value_noise`, `perlin_noise`, `simplex_noise`, `worley_noise` | None | `scale`: 8, 1 to 1024 |
| `fbm_noise`, `ridged_noise` | None | `scale`: 8, 1 to 1024. `octaves`: 5, 1 to 8 |
| `warp_noise` | None | `scale`: 8, 1 to 1024. `octaves`: 5, 1 to 8. `strength`: 1, 0 to 16 |
| `blend` | base, top, optional mask | `mode`: `mix`, or `add`, `multiply`, `screen`. `amount`: 1, 0 to 1 |
| `blur` | image | `radius`: 0.01, 0 to 1 |
| `color_ramp` | 1-channel image | `stops`: required, 2 to 256 arrays `[position, r, g, b]`. Each number is 0 to 1 |
| `bricks` | None | `columns`: 4, 1 to 1024. `rows`: 8, 1 to 1024. `mortar`: 0.01, `row_offset`: 0.5, `bevel`: 0.01, `variation`: 0.2, each 0 to 1 |
| `cells` | None | `mode`: `distance`, or `border`, `value`. `count`: 8, 1 to 1024 |
| `warp` | image, x offset, y offset | `amount`: 0.1, -10 to 10 |
| `normal` | 1-channel height | `strength`: 0.1, -10 to 10 |
| `heightmap` | None | `scale`: 4, 1 to 1024. `octaves`: 6, 1 to 8. `warp`: 0.5, 0 to 16 |
| `erode` | 1-channel height | `density`: 1, 0 to 1. `radius`: 2, 0 to 16. `lifetime`: 64, 1 to 1024. `inertia`: 0.6, 0 to 1. `capacity`: 16, 0 to 1024. `erosion`: 0.1, `deposition`: 0.05, `evaporation`: 0.02, each 0 to 1 |
| `biomes` | 1-channel height | `deep_water`: 0.4, `shallow_water`: 0.46, `sand`: 0.48, `rock`: 0.6, `snow`: 0.65, `forest`: 0.5, each 0 to 1. `rock_slope`: 6, 0 to 1024. `moisture_scale`: 6, 1 to 1024 |

- `scale` is the number of noise cells per tile side. `scale`, `octaves`, `columns`, `rows`, `count`, `radius` of `erode`, `lifetime`, and `moisture_scale` are whole numbers.
- `biomes` needs `deep_water`, `shallow_water`, `sand`, `rock`, and `snow` in ascending order.
- Each noise gives 1 channel. All noises tile, except `simplex_noise`.

## Operators and images

- An operator is a pure function: `(inputs, params, seed) -> image`.
- An operator has no global state and does not change its inputs.
- An image is square and holds float values. Its size is 1 to 8192 pixels.
- Operators use normalized coordinates, so a recipe looks the same at each image size. The exception is erosion, which works in pixels (#45).

## Determinism rules

The same recipe, seed, and size must give the same bytes with gcc, clang, Debug, and Release.

- The build uses `-ffp-contract=off`. This flag is set now.
- Never use `-ffast-math`.
- Use only `sqrt`, `floor`, and `fabs` from libm. Other functions can differ between libm versions.
  This rule is for the generator only. `src/game/` can use `sin`, `cos`, and `atan2`.
- A blur is 3 box passes. It does not use `exp`.
- Make one RNG call per statement. C++ does not fix the evaluation order of function arguments.
