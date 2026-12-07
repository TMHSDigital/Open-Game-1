---
id: 2026-12-06-02
date: 2026-12-06
goal: "Work through open issues: build-breaking, play-test checks, small code bugs and debt"
start_sha: 8828421a791b9431e42d8c97200e79c2a12da4ad
end_sha: 5ec3bf6ce7783855232f1ebfa46167a729729348
decisions: []
cameras: [char-front, char-side, char-three-quarter, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-12-06-02: Work through open issues: build-breaking, play-test checks, small code bugs and debt

## Narrative

A pass over the open issues, in the three groups the owner picked. The weapon material, which drew every weapon grey in the Steam build, now compiles: its texture parameters had defaults of the wrong type, and a new test catches that. The weapon holding test that failed once in a full run now waits in game time and says what it saw; the failure did not come back, so that issue stays open until it has passed ten full runs in a row. A strike's recovery and the guard no longer both write the arms' override, and the editor builders check their inputs before changing an asset.

Play-tests now check more than the game's own expectations. Each segment records its frame time, and a segment over 33.3 ms at the 95th percentile fails (the owner's budget; a recorded editor run's render thread is at 15 to 20 ms, and the packaged build at 10 to 15). Every error, ensure or game warning logged during a run is listed, and any not on an allowlist fails it. `og session end` now refuses to close a session that changed the game or its art without a play-test or captures made since, which is how this entry got its "Checked in the game" line. The strike build checks every clip frame by frame for stretched bones, joints past the ragdoll's limits, feet in or sliding on the floor and hands in the head or torso. It reports for now, at the owner's choice: the captured clips are over 57 limits, some of them real (the kick's standing foot jumps 30 cm in a frame). Next: fix those clips and settle the tolerances, so the check can fail the build (#143).

## Changes

- 6496a27 fix: weapon material compiles in the Shipping cook (#151)
- e9b83d6 test: weapon holding test waits in game time and says what it saw (#150)
- 2bb0cf8 fix: one writer for the arm override when blocking through a strike (#136)
- fd6d548 fix: editor builders validate before they change an asset (#135)
- 927d18f feat: play-tests check frame time and the game's log (#144, #145)
- 87cb350 feat: strike clip checks report stretch, joints, floor, slide, contact (#143)
- 091d1bc feat: og session end needs a check in the game after a game change (#147)
- d3edddb chore: release 0.1.34
- 5ec3bf6 docs: record Steam build 0.1.34 (BuildID 27193517)

## Decisions touched

_None._

## Checked in the game

Play-test `20261206-211216-punch-fight-weapon`: Played to the end. Checks: 43 of 43 passed. Log: not checked (a Shipping package logs nothing).

## Captures

![char-front](media/2026-12-06-02/char-front.webp)
![char-side](media/2026-12-06-02/char-side.webp)
![char-three-quarter](media/2026-12-06-02/char-three-quarter.webp)
![fp-owner-ahead](media/2026-12-06-02/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-12-06-02/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-12-06-02/fp-owner-pitch-60.webp)
![gym-lane](media/2026-12-06-02/gym-lane.webp)
![gym-ledges](media/2026-12-06-02/gym-ledges.webp)
![gym-overview](media/2026-12-06-02/gym-overview.webp)
![gym-physics-boxes](media/2026-12-06-02/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-12-06-02/gym-ragdoll.webp)
![gym-ramps](media/2026-12-06-02/gym-ramps.webp)
![gym-stairs-gaps](media/2026-12-06-02/gym-stairs-gaps.webp)
![plane-overview](media/2026-12-06-02/plane-overview.webp)
![stage-closeup](media/2026-12-06-02/stage-closeup.webp)
![stage-overview](media/2026-12-06-02/stage-overview.webp)
![tp-owner-front](media/2026-12-06-02/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-12-06-02/tp-owner-shoulder.webp)

## Clip

_No clip._
