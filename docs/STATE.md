# State

The orchestrator updates this file. Maximum 30 lines. GitHub Issues are the only todo list.

- **Milestone:** v0.1.0 Generator
- **Last merged PR:** #37 bricks and cells
- **Open PRs, in merge order:** #15 warp and normal-from-height (issue), then #16 JSON parser (issue)
- **Next issue:** #35 JSON numbers
- **Work order:** #35, #17, #18, #7, #19, #20, #21, #22, #23, #8, release, report
- **Blocked:** none

## Process

- The orchestrator squash-merges its own PRs when CI is 6/6 green and the review is APPROVE. The repo owner allowed this on 2026-12-13. Subagents never merge.
- PRs are stacked. Merge only the PR whose base is `main`. After a merge, set the base of the next PR to `main` first, then push the merge of `main`.
- The CLI (#7) comes before the recipes (#19), because the CI recipes job runs the CLI.
- Local clang needs `CXXFLAGS=--gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/15`. CI does not.
