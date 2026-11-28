# 0026: Two guards, high and body, each blocking its own height

Status: Accepted
Date: 2026-11-28
Issue: [#87](https://github.com/TMHSDigital/Open-Game-1/issues/87)
Supersedes: none

## Context

Holding the block raises a high guard: forearms in front of the face. Until now it took `BlockAbsorb` of any hit from in front within `BlockAngle`, whatever its height, so a front kick to the hip was reported as Blocked while the fists were at the chin (issue #80).

The obvious fix, a guard that covers only the head, does not work alone: every strike aims at the body. `UCSStrikeComponent::GetAimPointOn` holds the aim between 20 cm above the pelvis and `spine_04`, so a head-only guard would let almost every punch through a held block, and blocking would stop doing anything in a fight.

## Decision

- The held block (RMB, gamepad left trigger) is the **high guard**. Holding block while crouched (crouch is a toggle, LCtrl or B) is the **body guard**: the fists and elbows come down in front of the ribs. No new input.
- The two heights are split at the upper chest (the `spine_05` bone, tunable). Each guard fully covers hits at its own height: it takes `BlockAbsorb` of the hit, and the hit counts as Blocked, as before.
- A hit at the other height is not blocked. It lands and counts as landed, but the guard still takes some of it: `BlockOffHeightAbsorb` times `BlockAbsorb` right at the split, falling linearly to `BlockOffHeightAbsorbFar` times `BlockAbsorb` at `BlockOffHeightFalloff` cm or more from it. The absorbed part still costs stamina, as a blocked hit does.
- The direction rule is unchanged: a hit from behind or the side, outside `BlockAngle`, gets nothing from either guard.

## Consequences

- A body kick against a high guard now lands, reduced, as #80 asks. So does any strike whose contact is below the split. A punch that meets the forearms of a high guard is still blocked, because that contact is above the split.
- Blocking now asks the player to read the height of the attack and crouch for body shots, which is more to learn and more to show in the controls and the HUD.
- Crouched movement is slower, so the body guard is held at crouch speed. That is the cost of choosing it.
- Every block test (the defence tests, the `fight` play-test's block segments) must say which guard it holds. Found when it was built: the opponent's punches meet the forearms of a high guard, so their contact is above the split and the high guard still blocks them. The `fight` scenario's blocker keeps the high guard. A crouched player is mostly missed altogether, because the authored strikes are not steered down to a crouched target, so the scenario's body guard segment only records what happens.
- The body guard has no clip of its own yet. The fists are steered to it as the high guard's were before its clip (decision 0025). A clip can come later through the strike pipeline.
- Three values join the Defence tuning group (`BlockOffHeightAbsorb`, `BlockOffHeightAbsorbFar`, `BlockOffHeightFalloff`), and the guard component gains `GuardSplitBone` and the body guard's fist placement.

## Alternatives

- **Strikes can go high, and the high guard covers only high hits.** This is the most faithful option, but it needs head targets for the player's aim and the opponent's pattern, plus new strike clips. It was not chosen now, and remains open as a later step: with two guards in place, it only adds targets.
- **One guard, with its absorption scaled by hit height.** This is simple, but it never makes the player choose. A held block would still be the answer to everything, only weaker low down. Its falloff is kept here as the off-height share of each guard.
- **Keep the current rule** (any hit from in front). Rejected: it reports body kicks as blocked while the guard is at the face, which is the bug in #80.
- **A separate key or a toggle for the body guard.** Rejected in favour of block plus crouch: the gamepad has one free face button left, and ducking behind the elbows reads as crouching.

## Links

- Issue #80 (the bug), Issue #87 (this decision)
- Open decision: OD-025
- Decision 0025 (authored strikes, the high guard clip), decision 0020 (strikes and stamina)
