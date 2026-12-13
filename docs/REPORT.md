# Report: v0.1.0 Generator

Date: 2026-12-13. Release: https://github.com/myousaf64/Blightfall/releases/tag/v0.1.0

## Ran

| Command | Result |
|---|---|
| CI on PR #59 (release commit content) | 6 of 6 jobs pass |
| `release.yml` on tag `v0.1.0` | Pass. Asset: `blightgen-v0.1.0-linux-x86_64.tar.gz` |
| `./blightgen --version` from the downloaded asset | `blightgen 0.1.0` |
| The 6 recipes with seeds 42 and 7 at size 128, from the downloaded asset | All 26 PNG files match `tests/golden.sha256` |
| `blightgen recipes/stone.json 42 4096` | Exit 0, 28 s, 725 MB |
| `blightgen recipes/terrain.json 42 4096` | Exit 0, 18 s, 608 MB |

The times are from one developer machine and one run.

## Files

| Path | Content |
|---|---|
| `src/core/` | PCG32, image type, PNG writer, JSON parser |
| `src/noise/` | Value, Perlin, simplex, Worley, fBm, ridged, domain warp |
| `src/ops/` | 7 texture operators, heightmap, erosion, biome map |
| `src/graph/` | Recipe validation, evaluation, operator table |
| `src/main.cpp` | Command line |
| `recipes/` | Stone, dirt, rust metal, brick wall, blighted flesh, terrain |
| `tests/` | Unit tests, recipe test, golden hashes |
| `.github/workflows/` | CI and release |

## Checked

- **Tests:** `ctest` runs in each build job: gcc and clang, Debug and Release.
- **Sanitizers:** ASan and UBSan run the same tests in a separate job.
- **Determinism:** one golden file passes on both compilers, both build types, and the sanitizer build. A second run gives the same bytes.
- **Size 1:** each recipe gives exit 0.
- **Size 4096:** stone and terrain give exit 0. The other 4 recipes ran once at 4096 during development.
- **Size 0 and size 8193:** usage text, exit 2.
- **Empty recipe:** `a recipe must have 1 to 256 nodes`, exit 1.
- **Bad JSON:** `line 1, column 11: unexpected end of input`, exit 1.
- **Unknown op:** `unknown operator "nope" (node "a")`, exit 1.
- **Review:** a separate agent read each PR from #25 on. PR #9 had no review and no CI, because neither existed.

## Open

No issue has the label `blocked`. No v0.1.0 issue has the label `needs-human`.

Backlog, all P2:

- [#24](https://github.com/myousaf64/Blightfall/issues/24) 16-bit heightmap PNG output
- [#29](https://github.com/myousaf64/Blightfall/issues/29) Partial file after a failed PNG write
- [#36](https://github.com/myousaf64/Blightfall/issues/36) NaN mask pixel in blend
- [#45](https://github.com/myousaf64/Blightfall/issues/45) Weak erosion above 1024px
- [#49](https://github.com/myousaf64/Blightfall/issues/49) Erosion test gaps
- [#50](https://github.com/myousaf64/Blightfall/issues/50) Graph and command line test gaps

Limits:

- Some PRs are larger than 200 lines or 5 files. Each PR body or issue states why.
- A recipe render at size 8192 is UNVERIFIED.
- The release binary is UNVERIFIED on systems with an older glibc than Ubuntu 24.04.
