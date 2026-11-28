---
id: 2026-11-28-05
date: 2026-11-28
goal: "Work through open GitHub issues (#80 guards, #60 Escape, and the rest)"
start_sha: 0b54bd282129a730822ef5db6c21d097753fe8f9
end_sha: 1f4f083e6cef0a3909a4cdac094d83efb2aa1ec6
decisions: [ADR-0026, OD-025]
cameras: []
clip: null
---

# 2026-11-28-05: Work through open GitHub issues (#80 guards, #60 Escape, and the rest)

## Narrative

A pass over the open issues, built around the owner's guard decision (0026). The block held standing is now the high guard and held crouched is the body guard. Each blocks hits at its own height, split at the upper chest, and takes a falling share of hits at the other height, which land. A body kick through a high guard now lands, as #80 asked. Building it showed that the opponent's punches meet the forearms of a high guard, so it still blocks them. It also showed that a crouched player is mostly missed altogether, because strikes are not steered down to a crouched target; that is filed as #88. On the pause screen, Escape in a number box now drops the typed text before it closes anything, and the Tuning tab rebuilds when its character is replaced (#60). A ball thrown from point-blank range now hits with the speed it was thrown at (#61). The strike importer no longer logs a harmless bind-pose warning per clip (#85), and the punch test passed ten runs in a row (#71). On the tooling side (#50), the release script's upload modes live in one table, and both copies of the setup-checklist rule are checked against one fixture. Build 0.1.21 is on the development branch. Next: #88 (strikes against a crouched player), and the owner's play-test of the guards.

## Changes

- cff069a Decide two guards, high and body (ADR-0026, OD-025)
- db93c57 Share the decision label lookup and the checklist fixture (#50)
- 11f4205 Two guards: block covers only its own height (#80, ADR-0026)
- 41f91c5 Escape in a number box cancels the edit; rebuild a stale Tuning tab (#60)
- 0395e16 Seed nearby velocity when a ball is thrown point-blank (#61)
- 9421a1d Leave out the bind-pose warning on strike imports (#85)
- c6ecfb4 docs: README names decision 0026
- 9554045 Put the release upload modes in one table (#50)
- fce1b19 chore: release 0.1.21
- 8ad6b8a docs: record Steam build 0.1.21 (BuildID 26998765)
- 1f4f083 docs: README status for session 2026-11-28-05

## Decisions touched

- ADR-0026
- OD-025

## Captures

_No captures._

## Clip

_No clip._
