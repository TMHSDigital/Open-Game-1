# 0028: The next block is a first blunt one-handed melee weapon

Status: Accepted
Date: 2026-12-05
Issue: [#100](https://github.com/TMHSDigital/Open-Game-1/issues/100)
Supersedes: none

## Context

Fighters fight bare-handed, and the owner has said they stay that way until weapons arrive. The design brief names weapons as content a run can choose, next to maps, eras and combat styles, and decision 0016 gave runs a description that later content can name.

Decisions 0019 and 0020 both rejected "a first melee weapon" for the same reason: the duel had no choices yet, so a weapon would only be target practice. Since then the duel has gained several attacks (jab, straight, hooks, kick), stamina, two guards that each block their own height (0026) and bruising per body part (0027). That reason no longer holds.

A CC0 source for models was found: the 3dmodelscc0 Melee Weapons Pack, 21 realistic weapons (FBX with PBR textures) that fit the realistic art direction of decision 0021. The licence was confirmed on the listing on 2026-12-05 ("all offered under a CC0 public domain license").

The model is the cheap part of a weapon. Under decision 0025, strikes are authored motion with physics only for the hit reaction, and the CMU motion capture used under decision 0023 has few weapon swings. The grip, the swing motion and the weapon's hits on the body are most of the work.

## Decision

- The next block after bruising is a first melee weapon, and it is **blunt and one-handed**.
- It is one of six models from the CC0 3dmodelscc0 Melee Weapons Pack: nail bat, rusty pipe, hammer, crowbar, tire iron or police baton. Which one comes first is chosen when the block is planned.
- Its hits land as bruising through the existing damage store (decision 0027). There is no cutting, bleeding or dismemberment in this block.
- Bladed and two-handed weapons come in later blocks, each through its own decision.
- **Only these six models are imported now** (source FBX and textures under `Art/ThirdParty/MeleeWeaponsPack/`). Every other weapon in the pack is imported when a block uses it. The original archive is kept outside the repo.

## Consequences

- The hands get their next step without new damage systems: a weapon hit is a stronger, harder-edged hit that bruises the part it strikes.
- **New work this block needs:** a grip socket on the hand and a way to attach and drop a weapon; a swing motion for the weapon (authored, per decision 0025); hit detection along the weapon instead of the fist; how hard a weapon hit lands compared with a punch; how a guard takes a weapon hit; and a way to pick the weapon (in a run description or the playground).
- The models arrive as FBX at an unknown scale and pivot. Each one must go through the standard Blender export (`blender-to-unreal-export` skill) for scale, pivot at the grip and collision before it reaches Unreal.
- The repository grows by about 60 MB of Git LFS data for the six models, against about 26 MB before. Importing the rest of the pack later adds about 140 MB more, which is why it waits.
- Rejecting blades for now leaves the gore switch of decision 0021 unused for another block.

## Alternatives

- **A bladed weapon first (machete or knife):** rejected for now. It needs cut damage and ties into the gore and dismemberment setting of decision 0021, which do not exist yet. More work before the first weapon swing can be felt.
- **A two-handed weapon first (axe, sledgehammer, spade):** rejected for now. It needs a two-hand grip, new stances and heavier swing timing on top of the basic weapon work.
- **No weapon yet (a smarter opponent or real strike clips first):** rejected. The duel now has enough choices for a weapon to matter, and the owner's next step for the hands has always been weapons.
- **Import the whole pack now (about 200 MB):** rejected. Every clone downloads it, LFS data is hard to purge once pushed to a public repo, and most of the weapons have no block yet.
- **Import only the chosen first weapon:** rejected. The six blunt one-handers are small and are all candidates for this block, so having them in place lets the first one be picked by trying them.

## Links

- Open decision: OD-027 (Issue #100)
- Related: decisions 0016 (runs), 0019 and 0020 (weapon deferred), 0021 (realistic art, gore switch), 0023 (CMU motion capture), 0025 (authored strikes), 0026 (two guards), 0027 (bruising)
- Source: https://3dmodelscc0.itch.io/free-cc0-melee-weapons-pack (catalog entry `3dmodelscc0-melee-weapons`)
