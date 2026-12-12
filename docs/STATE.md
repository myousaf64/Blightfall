# State

The orchestrator updates this file. Maximum 30 lines. GitHub Issues are the only todo list.

- **Milestone:** v0.1.0 Generator
- **Last merged PR:** #30 value, Perlin, simplex noise
- **Open PRs, in merge order:** #31 Worley, fBm, ridged, domain warp
- **Next issue:** #13 blend, blur, color ramp
- **Work order:** #13, #14, #15, #16, #17, #18, #7, #19, #20, #21, #22, #23, #8
- **Blocked:** none

## Process

- The human merges. Claude Code settings block `gh pr merge` for the agent.
- PRs are stacked. Merge only the PR whose base is `main`. After a merge, set the base of the next PR to `main` first, then push the merge of `main`.
- The CLI (#7) comes before the recipes (#19), because the CI recipes job runs the CLI.
- Local clang needs `CXXFLAGS=--gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/15`. CI does not.
