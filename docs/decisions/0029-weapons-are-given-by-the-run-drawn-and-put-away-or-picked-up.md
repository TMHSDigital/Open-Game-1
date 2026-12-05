# 0029: Weapons are given by the run, drawn and put away, or picked up, and never knocked loose

Status: Accepted
Date: 2026-12-05
Issue: [#101](https://github.com/TMHSDigital/Open-Game-1/issues/101)
Supersedes: none

## Context

Decision 0028 chose a blunt one-handed weapon as the next block and imported six models (nail bat, rusty pipe, hammer, crowbar, tire iron, police baton). It did not say how a fighter comes to hold one, whether it can lose it, or where the swing's motion comes from.

Strikes are authored motion with physics only for the hit reaction (decision 0025), and the punch clips are cut from CMU motion capture (decision 0023). The CMU library has a short swordplay set (subject 2, takes 7 to 9). Looked at on 2026-12-05, it holds about three clear one-handed swings: real arcs from behind the body to in front, not punches, but slow (the wrist peaks at about 4 m/s, against 6 to 9 m/s for the boxing clips) and rising rather than chopping down. The clip pipeline also kept only joint positions, so the turn of the hand, which aims a held weapon, was lost.

## Decision

- **Three ways to have a weapon, all supported:**
  - the run setup says what the player and the fighting opponents start with, and how many loose weapons lie near the start;
  - one key (E, gamepad Y) draws a weapon from the right hip or puts it away; put away, the fighter fights bare-handed;
  - the same key picks up a loose weapon in reach in front, dropping any weapon already carried; G (gamepad: hold Y) drops the weapon.
- **A weapon is never knocked loose.** Knockdowns, ragdolls and get-ups keep it in the hand. Only the drop key, a pickup swap, a reset or a new run takes it away. This is for now; disarming can be decided later.
- **Swing motion comes from the CMU swordplay takes**, played about twice as fast, with the pipeline extended to keep the hand's rotation from the capture. The owner is shown the swings before the rest of the weapon is built on them; if they look wrong, the fallback is the Quaternius `Sword_Attack` clip (CC0, already in the project).
- Holding a weapon, the attack key swings a forehand, and pressing again throws a backhand. Kick, block and dodge are unchanged. With no weapon in hand everything plays as before.

## Consequences

- Weapons get a home in runs (decision 0016) and in free play at the same time, and the three ways share one weapon object in one of three states: held, put away, loose.
- Two new keys. The gamepad had only one free button, so the drop is a hold of the weapon button, and on the gamepad that button acts on release so a hold is never also a press.
- The run setup's version goes up; saved setups and run history from before read as "no weapons".
- The opponent swings its weapon in its existing pattern but does not pick up, draw or drop.
- Never losing a weapon keeps fights simple to read but takes away disarming as a way back into a fight. It stays possible later.
- Sped-up capture may look rushed; the owner's checkpoint after the clips is there to catch that before the weapon is built on top.
- The clip pipeline grows to carry hand rotation, which the punches did not need.

## Alternatives

- **Only one way to get a weapon (a run setting, a draw key, or pickups):** rejected by the owner, who wants all three possible.
- **A weapon flies out of the hand on every knockdown:** rejected for now. It makes knockdowns matter more and lets the other fighter grab it, but adds rules before the basic weapon has been felt.
- **Knocked loose only by hard hits to the arm:** rejected. Harder to read and to tune.
- **Swing motion from the Quaternius Sword_Attack clip:** kept as the fallback. One ready swing with the grip right, but stylised animation next to motion-captured boxing, and only one swing.
- **The boxing clips with a weapon in hand:** rejected. Fastest, but it reads as punching while holding a pipe.
- **A swing steered through the physics body:** rejected. Against decision 0025, and floaty when punches worked that way.

## Links

- Open decision: OD-028 (Issue #101)
- Related: decisions 0016 (runs), 0023 (CMU motion capture), 0025 (authored strikes), 0028 (a first blunt one-handed weapon)
