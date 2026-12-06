---
id: 2026-12-05-05
date: 2026-12-05
goal: "Captured boxer footwork for the guard idle and the stance shuffles (decision 0031)"
start_sha: a1ae57e6f739a693eac30911fce7c572740ea973
end_sha: 01b21028d07088c956c5a2caaec01af33f0d9123
decisions: [ADR-0031]
cameras: [char-front, char-side, char-three-quarter, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-12-05-05: Captured boxer footwork for the guard idle and the stance shuffles (decision 0031)

## Narrative

The owner chose the stance and guard next, so the keyframed guard bounce and the forward and side shuffles became a boxer's captured footwork (decision 0031). A scan of CMU subject 14's boxing takes found stretches where he holds the guard without punching; the extractor cuts them as loops, and the builder turns each so the hips sit at the stance's angle (the bounce) or the travel goes the clip's way (forward, to the right), then closes the loop as for the walk. The first bounce rocked the lead foot 25 cm, and the animated leg kicked a weapon lying in front out of reach, which a weapon test caught; the idle is now the calmest guard in the take, with the feet moving under 7 cm. The same wide stance put the feet outside the capsule, so a weapon dropped from the hand now waits to collide until it is clear of the whole posed body. A cap on movement in the stance at 110 cm/s, nearer real footwork, made the scripted jog-in punch miss, so it was left at 200 for the owner to decide: at that speed the captured steps play up to twice as fast. The captured boxer crouches and leans further forward than the old keyframed guard. Next: the lead hook and the kick, which have no usable capture in the database yet.

## Changes

- 07f96c5 feat: the guard bounce and stance shuffles are a boxer's captured footwork (decision 0031)
- 5c4bc05 test: the anim contract knows the shuffles and locomotion are captured loops (decision 0031)
- 3d9d7e0 fix: a calm captured guard, and dropped weapons stay clear of a wide stance (decision 0031, #140)
- 01b2102 docs: README status for session 2026-12-05-05

## Decisions touched

- ADR-0031

## Captures

![char-front](media/2026-12-05-05/char-front.webp)
![char-side](media/2026-12-05-05/char-side.webp)
![char-three-quarter](media/2026-12-05-05/char-three-quarter.webp)
![fp-owner-ahead](media/2026-12-05-05/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-12-05-05/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-12-05-05/fp-owner-pitch-60.webp)
![gym-lane](media/2026-12-05-05/gym-lane.webp)
![gym-ledges](media/2026-12-05-05/gym-ledges.webp)
![gym-overview](media/2026-12-05-05/gym-overview.webp)
![gym-physics-boxes](media/2026-12-05-05/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-12-05-05/gym-ragdoll.webp)
![gym-ramps](media/2026-12-05-05/gym-ramps.webp)
![gym-stairs-gaps](media/2026-12-05-05/gym-stairs-gaps.webp)
![plane-overview](media/2026-12-05-05/plane-overview.webp)
![stage-closeup](media/2026-12-05-05/stage-closeup.webp)
![stage-overview](media/2026-12-05-05/stage-overview.webp)
![tp-owner-front](media/2026-12-05-05/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-12-05-05/tp-owner-shoulder.webp)

## Clip

_No clip._
