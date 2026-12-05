---
id: 2026-12-05-04
date: 2026-12-05
goal: "Full-body motion-captured walk, jog and run (decision 0031)"
start_sha: f5ebc7093bf1eac917446d51009c33f4dbdf992f
end_sha: c49d569c6518d27228cff1cbd33bfc57dfcb11a9
decisions: [ADR-0031]
cameras: [char-front, char-side, char-three-quarter, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-12-05-04: Full-body motion-captured walk, jog and run (decision 0031)

## Narrative

After the owner approved the full-body strikes, the same retarget went to locomotion (decision 0031). The extractor now cuts one gait cycle from a straight take, from one left step to the next: a natural walk at 1.3 m/s (CMU 35_01), a jog at 3.2 m/s (35_17) and the fastest straight run in the database at 4.1 m/s (16_46). The builder poses every body bone from the capture, squares the hips to the travel, takes the travel out evenly so the clip plays in place, and spreads what is left between the last frame and the first over the cycle, so the loop has no jump. The clips replace the stand-ins in the ground blend space, and the jog in the stance one, each with its own stride speed, so the existing stride matching plays them at the right rate. The walk speed came down from 180 to 140 cm/s, near a real walk; the sprint still plays the run about 1.4 times faster. In play the walk now rolls heel to toe with the arms swinging opposite the legs, and the run leans into it. Still stand-ins: standing idle, crouching and jumping; still keyframed: the lead hook and the kick, and the stance shuffle. Those are next.

## Changes

- 2d083c8 feat: full-body motion-captured walk, jog and run (decision 0031)
- 9a78cb7 docs: CMU ledger row names the walking and running subjects (35, 16)
- aa72aeb docs: CMU ledger row lists the rear hook and locomotion clips
- c49d569 docs: README status for session 2026-12-05-04

## Decisions touched

- ADR-0031

## Captures

![char-front](media/2026-12-05-04/char-front.webp)
![char-side](media/2026-12-05-04/char-side.webp)
![char-three-quarter](media/2026-12-05-04/char-three-quarter.webp)
![fp-owner-ahead](media/2026-12-05-04/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-12-05-04/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-12-05-04/fp-owner-pitch-60.webp)
![gym-lane](media/2026-12-05-04/gym-lane.webp)
![gym-ledges](media/2026-12-05-04/gym-ledges.webp)
![gym-overview](media/2026-12-05-04/gym-overview.webp)
![gym-physics-boxes](media/2026-12-05-04/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-12-05-04/gym-ragdoll.webp)
![gym-ramps](media/2026-12-05-04/gym-ramps.webp)
![gym-stairs-gaps](media/2026-12-05-04/gym-stairs-gaps.webp)
![plane-overview](media/2026-12-05-04/plane-overview.webp)
![stage-closeup](media/2026-12-05-04/stage-closeup.webp)
![stage-overview](media/2026-12-05-04/stage-overview.webp)
![tp-owner-front](media/2026-12-05-04/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-12-05-04/tp-owner-shoulder.webp)

## Clip

_No clip._
