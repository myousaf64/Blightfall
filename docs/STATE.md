# State

The orchestrator updates this file. Maximum 30 lines. GitHub Issues are the only todo list.

- **Milestone:** v0.2.0 Playable demo
- **Last merged PR:** #76 nests, creatures, the gun and the HUD
- **In progress:** step 7 of #61, the release v0.2.0 (#69, PR #72)
- **Next:** a play test by the repo owner
- **Blocked:** none

## Process

- The orchestrator squash-merges its own PRs when CI is 6/6 green and the review is APPROVE. The repo owner allowed this on 2026-12-13. Subagents never merge.
- PRs are stacked. Merge only the PR whose base is `main`. After a merge, set the base of the next PR to `main` first, then push the merge of `main`.
- Local clang needs `CXXFLAGS=--gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/15`. CI does not.
