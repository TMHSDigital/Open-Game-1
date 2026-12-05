---
id: 2026-12-05-01
date: 2026-12-05
goal: "Open the first melee weapon decision and import the CC0 melee weapons pack"
start_sha: 7c3a032c7cf151d91f57bfe7ba78d3540fcbc56e
end_sha: a36eb1f645317baaa44bd80fdc78dc37fe191851
decisions: [OD-027, ADR-0028]
cameras: []
clip: null
---

# 2026-12-05-01: Open the first melee weapon decision and import the CC0 melee weapons pack

## Narrative

Fighters have been bare-handed by design until weapons arrive. Decisions 0019 and 0020 put off a weapon because the duel had no choices yet. With several attacks, stamina, two guards and bruising now in, the question came back as OD-027 (Issue #100). The owner chose a blunt one-handed weapon for the next block (decision 0028). Its hits land as bruising, so it needs no cutting or gore work. Bladed and two-handed weapons wait for later blocks. The models come from the CC0 3dmodelscc0 Melee Weapons Pack. Its licence was confirmed on the source listing, and the original archive was downloaded from there. To keep the public repository small, only six weapons were imported, with their source FBX and textures under `Art/ThirdParty/MeleeWeaponsPack/`: nail bat, rusty pipe, hammer, crowbar, tire iron and police baton. That is about 60 MB of the pack's 200 MB, with a ledger row and credits. Nothing in the game changed this session. Next is planning the weapon block: choose the first of the six, take it through the Blender export with its pivot at the grip, then add a hand socket, a swing motion and hit detection along the weapon.

## Changes

- 7c79967 docs: open OD-027, the first melee weapon
- 5d633fb docs: decision 0028, a first blunt one-handed melee weapon (OD-027)
- b8dc1c1 assets: import six blunt one-handed weapons from the CC0 3dmodelscc0 Melee Weapons Pack (decision 0028)
- a36eb1f docs: README names decision 0028 and session 2026-12-05-01

## Decisions touched

- OD-027
- ADR-0028

## Captures

_No captures._

## Clip

_No clip._
