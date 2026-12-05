---
id: 2026-12-05-03
date: 2026-12-05
goal: "Weapon spawn menu on its own key; animation realism: strike torso and hips, strike speeds, walking, stance movement"
start_sha: 622a31b2d4a6e37e65e137f1538aa5160e62d202
end_sha: 009fd81185b46cacf908df44725b936781295010
decisions: [OD-029, OD-030, ADR-0030, ADR-0031]
cameras: [char-front, char-side, char-three-quarter, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-12-05-03: Weapon spawn menu on its own key; animation realism: strike torso and hips, strike speeds, walking, stance movement

## Narrative

The owner asked for a way to spawn weapons on demand and said the animation did not look real: the torso did not move in strikes, speeds were off and the walk was wrong. A play-test confirmed it. The strike builder posed its own guard and moved it by a few captured curves, with the hip turn capped at 12 degrees for the jab, so a straight read as an arm reaching out from a square body; the walk, jog and sprint were still the stand-in clips decision 0023 had meant to replace. The owner chose a full-body motion capture retarget (decision 0031) and a weapon menu on its own key that puts the weapon straight in the hand (decision 0030).

The weapon menu opens on B without pausing: the player's six weapons and Drop in one column, the opponent's and Take away in the other, by click or digit. Building it showed that any weapon let go from a hand was thrown four to five metres, because it went loose inside the hand, arm and legs; it now passes through bodies until it is clear of the fighter (#140). The jab, cross and rear hook are now full-body retargets of a CMU boxer: every body bone follows the capture, the boxer's drift while circling is taken out, cuts start and end in the guard, and only the punching wrist is steered onto the target. In play the cross drives off the rear leg and turns the hips about 50 degrees. The lead hook's only cut is a straight-armed swing, so it stays keyframed, as does the kick. Next: the owner looks at the new strikes, then the walk, jog, sprint and stance movement get the same treatment.

## Changes

- 65fab5f docs: decisions 0030 (weapon spawn menu) and 0031 (full-body CMU retargets), OD-029 and OD-030
- 962a008 fix: a weapon let go from a hand falls at the feet instead of being thrown (#140)
- e5dfcff feat: weapon spawn menu on B puts any weapon in either fighter's hand (decision 0030)
- 0809f89 feat: full-body motion-captured jab, cross and rear hook (decision 0031)
- 009fd81 docs: README status for session 2026-12-05-03

## Decisions touched

- OD-029
- OD-030
- ADR-0030
- ADR-0031

## Captures

![char-front](media/2026-12-05-03/char-front.webp)
![char-side](media/2026-12-05-03/char-side.webp)
![char-three-quarter](media/2026-12-05-03/char-three-quarter.webp)
![fp-owner-ahead](media/2026-12-05-03/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-12-05-03/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-12-05-03/fp-owner-pitch-60.webp)
![gym-lane](media/2026-12-05-03/gym-lane.webp)
![gym-ledges](media/2026-12-05-03/gym-ledges.webp)
![gym-overview](media/2026-12-05-03/gym-overview.webp)
![gym-physics-boxes](media/2026-12-05-03/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-12-05-03/gym-ragdoll.webp)
![gym-ramps](media/2026-12-05-03/gym-ramps.webp)
![gym-stairs-gaps](media/2026-12-05-03/gym-stairs-gaps.webp)
![plane-overview](media/2026-12-05-03/plane-overview.webp)
![stage-closeup](media/2026-12-05-03/stage-closeup.webp)
![stage-overview](media/2026-12-05-03/stage-overview.webp)
![tp-owner-front](media/2026-12-05-03/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-12-05-03/tp-owner-shoulder.webp)

## Clip

_No clip._
