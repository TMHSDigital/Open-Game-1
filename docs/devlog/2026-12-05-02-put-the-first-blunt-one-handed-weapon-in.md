---
id: 2026-12-05-02
date: 2026-12-05
goal: "Put the first blunt one-handed weapon into the game (decision 0028)"
start_sha: c1345e39fb25c58f9af5798a80c70eea81e13ef3
end_sha: 85b5b85cd29b581446b6e1ef74ec38c95a3346fc
decisions: [ADR-0029, OD-028, ADR-0028]
cameras: [char-front, char-side, char-three-quarter, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-12-05-02: Put the first blunt one-handed weapon into the game (decision 0028)

## Narrative

Weapons are in the game. Decision 0029 settles how a fighter gets one: the Run tab hands it out, E draws it from the right hip or puts it away, and E also picks up a weapon lying in reach in front, while G (or holding E) drops it. A weapon never comes loose on its own, even on a knockdown. The six blunt weapons from the CC0 pack were exported with their pivot at the grip and brought into Unreal. Their two swings, a level forehand and the backhand after it, were cut from CMU motion-captured swordplay and played twice as fast. The capture's hand markers held the pipe straight up, so the weapon is aimed along the swing instead. The owner looked at the swings before anything was built on them. With a weapon in hand the attack key swings, the whole weapon past the fist can hit, and its hits land harder than a punch through the same rules for staggering, knockdowns, the guard and bruising. A fighting dummy given a weapon swings where it used to jab. The movement gym has all six weapons beside the start. An independent review found that the exported weapon files recorded a temp path naming the account and that a packaged build would not have contained the weapon meshes. Both were fixed before anything was pushed, and the secrets scan now catches such paths. Build 0.1.27 is on the development branch. Next is tuning: one pipe forehand currently throws a dummy through the air, which is far too strong, and a few smaller issues from the review remain (holding the weapon key through a swing, pausing with E held, armed dummies still hooking with the weapon hand).

## Changes

- 3cd6f53 docs: decision 0029, how weapons are held, gained and swung (OD-028)
- 559cd13 assets: export and import the six blunt weapons (decision 0028)
- 109d8e3 art: build weapon swings from CMU swordplay (decision 0029)
- 553ee3d art: weapon forehand and backhand swings from CMU swordplay (decision 0029)
- f64289a feat: weapon data, weapon actor and holding a weapon (decision 0029)
- 8e7f604 feat: weapon swings and weapon hits (decision 0029)
- 70a18c9 feat: weapon and drop keys (decision 0029)
- e110d53 feat: weapons in the run setup (decision 0029)
- 56c01a3 feat: an armed opponent swings its weapon (decision 0029)
- a502283 feat: weapon rack in the gym and a weapon play-test scenario (decision 0029)
- fa28d5c docs: weapons in the README, systems map, workflows and tools; always cook the weapons
- 11ef3db fix: keep account names out of exported assets
- 5bcde06 docs: the home-path secrets rule in TOOLS; tidy a test import
- cdcb9ce chore: release 0.1.27
- 85b5b85 docs: record Steam build 0.1.27 (BuildID 27170849)

## Decisions touched

- ADR-0029
- OD-028
- ADR-0028

## Captures

![char-front](media/2026-12-05-02/char-front.webp)
![char-side](media/2026-12-05-02/char-side.webp)
![char-three-quarter](media/2026-12-05-02/char-three-quarter.webp)
![fp-owner-ahead](media/2026-12-05-02/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-12-05-02/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-12-05-02/fp-owner-pitch-60.webp)
![gym-lane](media/2026-12-05-02/gym-lane.webp)
![gym-ledges](media/2026-12-05-02/gym-ledges.webp)
![gym-overview](media/2026-12-05-02/gym-overview.webp)
![gym-physics-boxes](media/2026-12-05-02/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-12-05-02/gym-ragdoll.webp)
![gym-ramps](media/2026-12-05-02/gym-ramps.webp)
![gym-stairs-gaps](media/2026-12-05-02/gym-stairs-gaps.webp)
![plane-overview](media/2026-12-05-02/plane-overview.webp)
![stage-closeup](media/2026-12-05-02/stage-closeup.webp)
![stage-overview](media/2026-12-05-02/stage-overview.webp)
![tp-owner-front](media/2026-12-05-02/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-12-05-02/tp-owner-shoulder.webp)

## Clip

_No clip._
