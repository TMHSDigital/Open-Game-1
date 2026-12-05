# 0031: Strikes and locomotion are full-body CMU retargets

Status: Accepted
Date: 2026-12-05
Issue: [#139](https://github.com/TMHSDigital/Open-Game-1/issues/139)
Supersedes: none

## Context

Where do strike and locomotion clips come from: full-body CMU retargets, or the scripted builder that drives its own pose by a few captured joint curves?

The scripted strikes barely turn the hips and torso and the walk is a stylised stand-in; the owner finds neither realistic.

A play-test on 2026-12-05 showed why. The strike builder (Art/Characters/Base/Strikes/build_strikes.py) poses its own guard and moves it by a handful of captured curves: the hip and shoulder turn (capped at 12 and 22 degrees for the jab, 45 and 65 for the cross), the wrists and the feet. Everything else (weight shift, the knees, the heel pivot, the lean into the punch) is the script's, so a straight reads as an arm reaching out from a square body. The hooks and the kick are hand-set. The walk, jog and sprint are still the Quaternius stand-ins decision 0023 meant to replace, and the walk runs at 180 cm/s where a normal walk is about 130 to 140.

## Decision

The jab, cross, both hooks, the kick, idle, walk, jog, sprint and the stance shuffle become full-body clips retargeted from CMU motion capture onto the base character, every bone taken from the capture, as decision 0023 set out. Strikes come first and are shown to the owner before the locomotion is replaced. The scripted strike builder, which drives its own guard pose by a few captured joint curves, is retired for each clip as its retarget works; it stays for motions the database lacks.

## Consequences

- A real pipeline is needed: the CMU ASF/AMC takes (downloaded from the CMU site only, decision 0023) are converted by script, cut, cleaned (loops, foot contacts, smoothing) and retargeted onto SK_BaseCharacter, all redoable from the raw takes. The raw takes stay out of the repository.
- The game still needs each strike's fist to land where it aims and inside its active window (CSStrikeMove.cpp, strikes.json, the anim contract test). Captured strikes may reach less far or land later than the scripted ones, so the active windows and reach tuning are re-measured per clip.
- Captured motion carries the boxer's footwork. A strike clip that steps moves the feet under a character that does not move; root motion is either flattened or used, decided per clip from what looks right.
- The stride-matching (play rate, stride scale) is retuned for the new locomotion, and walk speed comes down toward a real walk.
- This takes several sessions. Until a clip's retarget works, the old clip stays.

## Alternatives

- **Retune the scripted clips** (wider turn limits, weight shift, heel pivot): rejected as the fix. Quick, but it stays an approximation of a person and would need redoing anyway.
- **Retune now and retarget later:** rejected. The retune would be thrown away.
- **Other libraries (Mixamo and similar):** not allowed. Their terms do not permit the files in a public repository.

## Links

- Open decision: OD-030
- Implements 0023; follows 0025 (strikes are authored motion, physics only for the hit reaction) and 0029 (swings from CMU swordplay).
