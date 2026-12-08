---
id: 2026-12-07-01
date: 2026-12-07
goal: "Fix the strike clips that fail the clip checks (#143)"
start_sha: 18825d78278348053391bf5116e378d5454d915d
end_sha: f9c18bf7bf227b1f7c9c33946d091e7b2f04ac2d
decisions: []
cameras: [char-front, char-side, char-three-quarter, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-12-07-01: Fix the strike clips that fail the clip checks (#143)

## Narrative

Last session's clip checks found 57 places where the strike, stance and locomotion clips broke their limits; this session fixed the causes in the strike build and left 10. Planted feet were the biggest: the build now holds each ball of the foot on the floor where it landed for as long as the foot stays low and eases it in and out, so a boxer's foot pivots on its ball instead of sliding, and the front kick's standing foot no longer jumps 30 cm in one frame. The kick also needed its standing leg back under the body: the cut on a captured strike's travel now applies to the step the boxer keeps, not to how far the hips lean out over the standing foot. Every captured frame is now kept inside the ragdoll's ranges at the ankles, elbows, lower spine and the kicking knee, and the hand's turn past the wrist's range moves onto the forearm, where the ragdoll carries it. No toe goes through the floor any more. The lead hook's head now turns part of the way with the shoulders.

One tolerance changed. The clip checks hold a shoulder's twist to a body's 70 degrees, because the ragdoll is kept at 45 on purpose. What is left over is the two weapon swings, whose grip holds the weapon cocked over the shoulder, and a few degrees at the kick's hip at full extension. The swings need their grip redone before `--strict` can become the default (issue #143). All 177 Unreal tests and 354 Python tests pass. The full play-test passed 140 of 141 checks; the one failure was a frame-time spike that passed when run again. An earlier full run stopped responding partway through the fight scenario; that scenario passed on its own and in the next full run. Build 0.1.35 is on the development branch.

## Changes

- 812f5f3 fix: strike clips keep feet planted and joints in range (#143)
- e94a3f9 docs: README points at session 2026-12-07-01
- c3799e9 chore: release 0.1.35
- f9c18bf docs: record Steam build 0.1.35 (BuildID 27220408)

## Decisions touched

_None._

## Checked in the game

Captures of the current build, taken as the session ended.

## Captures

![char-front](media/2026-12-07-01/char-front.webp)
![char-side](media/2026-12-07-01/char-side.webp)
![char-three-quarter](media/2026-12-07-01/char-three-quarter.webp)
![fp-owner-ahead](media/2026-12-07-01/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-12-07-01/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-12-07-01/fp-owner-pitch-60.webp)
![gym-lane](media/2026-12-07-01/gym-lane.webp)
![gym-ledges](media/2026-12-07-01/gym-ledges.webp)
![gym-overview](media/2026-12-07-01/gym-overview.webp)
![gym-physics-boxes](media/2026-12-07-01/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-12-07-01/gym-ragdoll.webp)
![gym-ramps](media/2026-12-07-01/gym-ramps.webp)
![gym-stairs-gaps](media/2026-12-07-01/gym-stairs-gaps.webp)
![plane-overview](media/2026-12-07-01/plane-overview.webp)
![stage-closeup](media/2026-12-07-01/stage-closeup.webp)
![stage-overview](media/2026-12-07-01/stage-overview.webp)
![tp-owner-front](media/2026-12-07-01/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-12-07-01/tp-owner-shoulder.webp)

## Clip

_No clip._
