# State

The orchestrator updates this file. Maximum 30 lines. GitHub Issues are the only todo list.

- **Milestone:** v0.1.0 Generator, complete
- **Last merged PR:** #56 terrain recipe
- **Next:** tag v0.1.0, then docs/REPORT.md, then the plan for phase 2
- **Blocked:** none

## Process

- The orchestrator squash-merges its own PRs when CI is 6/6 green and the review is APPROVE. The repo owner allowed this on 2026-12-13. Subagents never merge.
- PRs are stacked. Merge only the PR whose base is `main`. After a merge, set the base of the next PR to `main` first, then push the merge of `main`.
- Local clang needs `CXXFLAGS=--gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/15`. CI does not.
