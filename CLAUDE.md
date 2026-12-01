# Lightwind: instructions for coding agents

Before any work, read [PHILOSOPHY.md](PHILOSOPHY.md) and
[wiki/INDEX.md](wiki/INDEX.md) and [wiki/gaps.md](wiki/gaps.md), then only the wiki pages the task needs.

A change is not finished until the wiki matches it:

1. Update every page the change made untrue, in the same change.
2. Give each bug, decision and experiment its own page, following the index.
3. Add new pages to the index.
4. Add one line to the top of [wiki/log.md](wiki/log.md).

A change is not finished until `./check` passes.

Never put game content in engine code.
See [0010](wiki/decisions/0010-engine-game-separation.md).

Do not present proposals as decisions, or unmeasured numbers as results.
Do not change the meaning of PHILOSOPHY.md without the owner's approval.
