# 0030: A weapon spawn menu puts any weapon in the player's hand

Status: Accepted
Date: 2026-12-05
Issue: [#138](https://github.com/TMHSDigital/Open-Game-1/issues/138)
Supersedes: none

## Context

How does a player get a weapon on demand, outside a run's setup and the loose weapons on the floor?

Trying the six weapons means starting a run with the right setup or walking to a loose one; there is no quick way to switch weapons or arm the opponent while playing.

## Decision

A weapon spawn menu opens on its own key and the game keeps running while it is open. Picking a weapon puts it straight into the player's hand; a weapon already held is dropped. The menu also has a row to drop the held weapon and rows to give the opponent a weapon or take it away. This adds a fourth way to have a weapon to decision 0029; its other rules stand.

## Consequences

- One more input action and key, bound like the others (create_input_assets.py, DefaultGame.ini and the input tests).
- The menu takes the mouse while it is open but does not pause, so the opponent can still hit the player while a weapon is being chosen. This is deliberate: it is a sandbox tool, not a pause.
- A spawned weapon is the same weapon object as a drawn or picked-up one (held state), so the never-knocked-loose rule, the put-away key and the drop key all apply to it unchanged.
- A weapon dropped by a spawn stays loose on the floor, like a pickup swap, and goes away at a reset or a new run.
- In a run, spawning a weapon bypasses the run setup. Run results do not record it for now.

## Alternatives

- **A Weapons tab in the pause screen:** rejected. Pausing to switch weapons breaks the flow of trying them out mid-fight.
- **Both a quick menu and a pause tab:** rejected for now. Two places to maintain for the same list.
- **Spawn on the floor in front, picked up with E:** rejected by the owner. One more step for every weapon tried.

## Links

- Open decision: OD-029
- Amends 0029 (how a fighter comes to hold a weapon); builds on 0028.
