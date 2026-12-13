# Contributing

## Work items

- GitHub Issues are the only todo list.
- One issue has one branch and one PR. If an issue is too large, split it.
- Name the branch `<type>/<issue#>-<slug>`. Example: `feat/12-value-noise`.
- A PR has about 200 changed lines and 5 files at most.
- The PR body contains `Closes #N`.
- A new dependency needs an issue with the `needs-human` label. Wait for the decision.

## Tests first

1. Write a test that fails.
2. Write the smallest code that passes.
3. Run all the builds below before you push.

Never skip or weaken a test.

## Build and test

Run these commands from the repo root. They cover gcc and clang, in Debug and in Release.

```sh
for cxx in g++ clang++; do
  for type in Debug Release; do
    dir="build-$cxx-$type"
    cmake -S . -B "$dir" -DCMAKE_CXX_COMPILER="$cxx" -DCMAKE_BUILD_TYPE="$type" &&
      cmake --build "$dir" --parallel &&
      ctest --test-dir "$dir" --output-on-failure --no-tests=error || echo "FAILED: $dir"
  done
done
```

Run ASan and UBSan:

```sh
cmake -S . -B build-sanitize -DCMAKE_BUILD_TYPE=Debug -DBLIGHT_SANITIZE=ON &&
  cmake --build build-sanitize --parallel &&
  ctest --test-dir build-sanitize --output-on-failure --no-tests=error
```

Obey the determinism rules in [ARCHITECTURE.md](ARCHITECTURE.md#determinism-rules).

## Golden hashes

`ctest` renders each recipe with the seeds 42 and 7, and compares each PNG with `tests/golden.sha256`.
All builds use the same file. If only some builds fail, the output is not deterministic. Fix the code.

Update the hashes only when you add, remove, or change a recipe, or change the output on purpose:

```sh
tests/golden.sh --update build-g++-Release/blightgen
```

Commit the new hashes in the same PR. The PR body must state why the hashes changed.

## Commits, versions, and changelog

- Use [Conventional Commits](https://www.conventionalcommits.org/). Example: `feat: add value noise`.
- Use [SemVer](https://semver.org/). The version is in `CMakeLists.txt`, `src/main.cpp`, and the smoke test.
- Add a line to `docs/CHANGELOG.md` under `[Unreleased]` in the same PR.
- A release tag is `v<version>`. The release workflow fails if the tag and `blightgen --version` differ.

## Stacked PRs

A PR can have the branch of an earlier PR as its base.

1. The repo owner or the orchestrator merges, only with green CI and an APPROVE review. Other agents never merge.
2. Merge only the PR whose base is `main`. Use a squash merge.
3. Change the base of the next PR to `main`.
4. Merge `origin/main` into the branch of the next PR. Run the tests, then push.
5. Wait for CI, then start again at step 1.

Never rebase or force-push a branch. Never push to `main`.

## CI failures

Make at most 3 attempts to fix CI on a PR. Then add the `blocked` label and stop.
