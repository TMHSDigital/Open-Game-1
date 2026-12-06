---
id: 2026-12-05-06
date: 2026-12-05
goal: "A captured lead hook and kick (decision 0031)"
start_sha: 2c011aae9e3885580aa07f41bbb19239cfc5738f
end_sha: 44f16b45709e6f076100d7378521e28e72d020f6
decisions: [ADR-0031]
cameras: [char-front, char-side, char-three-quarter, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-12-05-06: A captured lead hook and kick (decision 0031)

## Narrative

The owner asked for a captured lead hook and kick, with foot locking and a cap on body travel to make poor cuts usable. Captured strikes now hold each foot where the capture has it planted (leg IK) and move the body at most 15 cm, so a boxer's step-in no longer slides the feet; the jab, cross and rear hook were rebuilt with both. The CMU motion search found front kicks by a martial artist (subject 144); one is now the game's kick, full body, with the ball of the foot steered to hip height. Without that, the capture's head-high kick passed over a crouched target, which the fight play-test caught: the opponent's kicks at a crouched player missed, and now reach the body guard. The lead hook did not work out: the best candidate from subject 13, even with the travel capped, drops the fist low and drives it mostly straight forward, and it missed the head in the move tests, so the keyframed lead hook stays. All 172 automation tests pass. Left: a lead hook from another source, and the stand-in idle, crouch and jump.

## Changes

- 36765d1 feat: a captured front kick, foot locking and a travel cap for captured strikes (decision 0031)
- 44f16b4 docs: README status for session 2026-12-05-06

## Decisions touched

- ADR-0031

## Captures

![char-front](media/2026-12-05-06/char-front.webp)
![char-side](media/2026-12-05-06/char-side.webp)
![char-three-quarter](media/2026-12-05-06/char-three-quarter.webp)
![fp-owner-ahead](media/2026-12-05-06/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-12-05-06/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-12-05-06/fp-owner-pitch-60.webp)
![gym-lane](media/2026-12-05-06/gym-lane.webp)
![gym-ledges](media/2026-12-05-06/gym-ledges.webp)
![gym-overview](media/2026-12-05-06/gym-overview.webp)
![gym-physics-boxes](media/2026-12-05-06/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-12-05-06/gym-ragdoll.webp)
![gym-ramps](media/2026-12-05-06/gym-ramps.webp)
![gym-stairs-gaps](media/2026-12-05-06/gym-stairs-gaps.webp)
![plane-overview](media/2026-12-05-06/plane-overview.webp)
![stage-closeup](media/2026-12-05-06/stage-closeup.webp)
![stage-overview](media/2026-12-05-06/stage-overview.webp)
![tp-owner-front](media/2026-12-05-06/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-12-05-06/tp-owner-shoulder.webp)

## Clip

_No clip._
