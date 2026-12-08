---
id: 2026-12-08-01
date: 2026-12-08
goal: "Redo the weapon swing grip so the wrist and forearm stay in range"
start_sha: 3d9b0c613d7eec968f929394cf63d4f599a14739
end_sha: 0ece5383baa0ef077b2ccb7f507fa1e0a595c0be
decisions: []
cameras: [char-front, char-side, char-three-quarter, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-12-08-01: Redo the weapon swing grip so the wrist and forearm stay in range

## Narrative

The weapon swings were the last clips the clip checks flagged in any number: the build aimed the weapon and set the hand to match, which bent the wrist up to 124 degrees and turned the forearm far past what the ragdoll allows. The grip is now fitted instead of forced. The forearm turns about its length and the hand at the wrist, each only as far as its range, and the build picks the turn that points the weapon nearest its aim. The weapon still rests over the shoulder in the guard and sweeps across at shoulder height. It ends at most 32 degrees from where the old grip aimed it, in the forehand's guard, and 7 degrees on average. The guard hand's forearm, the head and the feet are clamped the same way, and the swinging arm's elbow swings out when the shoulder passes its range.

The front kick's hip was the other one over. The kick now tips the pelvis back about the line through the hips, as a kicker leans back at full extension, and swings the knee again until the hip is inside its range. Both feet stay where they were, so the kick lands on the same target. Widening the hip's twist to a body's range was tried and turned out not to be needed, so the ragdoll's own limits stay.

With no clip over any check, the checks now fail the build by default; `--report-only` exports anyway. Issue #143 is closed. The full play-test passed 138 of 141 checks: the three misses are frame-time spikes in segments that do not use these clips, the same kind seen before. Build 0.1.36 is on the development branch.

## Changes

- 2fefc27 Keep the weapon grip and the kick's hip inside the ranges; checks fail the build (#143)
- 53ac72f chore: release 0.1.36
- 0ece538 docs: record Steam build 0.1.36 (BuildID 27245198)

## Decisions touched

_None._

## Checked in the game

Captures of the current build, taken as the session ended.

## Captures

![char-front](media/2026-12-08-01/char-front.webp)
![char-side](media/2026-12-08-01/char-side.webp)
![char-three-quarter](media/2026-12-08-01/char-three-quarter.webp)
![fp-owner-ahead](media/2026-12-08-01/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-12-08-01/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-12-08-01/fp-owner-pitch-60.webp)
![gym-lane](media/2026-12-08-01/gym-lane.webp)
![gym-ledges](media/2026-12-08-01/gym-ledges.webp)
![gym-overview](media/2026-12-08-01/gym-overview.webp)
![gym-physics-boxes](media/2026-12-08-01/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-12-08-01/gym-ragdoll.webp)
![gym-ramps](media/2026-12-08-01/gym-ramps.webp)
![gym-stairs-gaps](media/2026-12-08-01/gym-stairs-gaps.webp)
![plane-overview](media/2026-12-08-01/plane-overview.webp)
![stage-closeup](media/2026-12-08-01/stage-closeup.webp)
![stage-overview](media/2026-12-08-01/stage-overview.webp)
![tp-owner-front](media/2026-12-08-01/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-12-08-01/tp-owner-shoulder.webp)

## Clip

_No clip._
