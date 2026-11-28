---
id: 2026-11-28-07
date: 2026-11-28
goal: "Bruising: per-region damage that darkens the body as it is hit"
start_sha: e3964297f5acdc9886fe1dfac7695cff84704570
end_sha: be7d5594c4411144d82f6738af9973cafa2f9768
decisions: [ADR-0027, OD-026, ADR-0021]
cameras: []
clip: null
---

# 2026-11-28-07: Bruising: per-region damage that darkens the body as it is hit

## Narrative

Body parts now bruise as they are hit. The owner chose the look, the lifetime and the scope, recorded as decision 0027: each body part darkens toward red, then purple, as hits land on it; bruises stay until the characters are reset; and the damage is visual only for now. Damage per body part is kept by a new component on every character, fed by each landed hit's velocity change after the guard's share. It is written to the mesh's vertex colours, spread by the skin weights, so a bruise follows the part and fades across the joints. A new skin material reads it, and a Show bruises setting hides it. Two things only showed up in a packaged play-test, and both are fixed: Python could not set the mesh's material slot, so a small editor helper does it, and without the skeletal mesh usage flag a package drew the default material. Real strikes land 50 to 220 cm/s and kicks about 340, so BruiseFullSpeed is 250: a jab and a straight turn the head purple. Next: the owner's play-test of how fast bruises build, and later the stored damage can weaken limbs or feed gore.

## Changes

- 6ce6454 docs: decision 0027, bruising per body part (OD-026)
- 8312794 feat: bruising, damage per body part (decision 0027)
- 4401201 chore: release 0.1.23
- 35ff3e6 docs: record Steam build 0.1.23 (BuildID 27001600)
- be7d559 docs: README status for session 2026-11-28-07

## Decisions touched

- ADR-0027
- OD-026
- ADR-0021

## Captures

_No captures._

## Clip

_No clip._
