---
id: 2026-11-28-04
date: 2026-11-28
goal: "Fix CI: ruff B023 in the strike builder (#86)"
start_sha: 7b3bcbedcf3341a3ac848ffa785b8b3ce26d3286
end_sha: 2f90641df25e2058e888fddb1635358e3916b7b2
decisions: []
cameras: []
clip: null
---

# 2026-11-28-04: Fix CI: ruff B023 in the strike builder (#86)

## Narrative

CI on main is green again after ten red pushes (#86). The last cause was ruff's B023 in the strike builder: a nested helper in the motion capture path read two loop variables by closure. They are now bound as default arguments. A full scratch build of the strikes gives a table identical to the committed one, keyed-pose digests included, so no clip changed. The other cause, the README Steam sentence, was fixed in the previous session. No game behaviour changed, so there was no development upload. Next: the high guard decision (#80).

## Changes

- 7d8e3ba Bind loop values in the mocap pose helper to clear ruff B023 (#86)
- 2f90641 docs: README status for session 2026-11-28-04

## Decisions touched

_None._

## Captures

_No captures._

## Clip

_No clip._
