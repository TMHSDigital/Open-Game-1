# 0027: Bruising per body part, kept until reset, visual only for now

Status: Accepted
Date: 2026-11-28
Issue: [#89](https://github.com/TMHSDigital/Open-Game-1/issues/89)
Supersedes: none

## Context

The owner asked for body parts to bruise as they take damage, so that, for example, an arm hit twice is a darker red than an arm hit once. Before this the game had no damage at all. A hit was only a physics impulse that staggered or knocked a character down, and nothing remembered it. Decision 0021 had already said that damage needs a place to live, per body part, and that every gory effect needs a switch so the game also works with it off. The design brief also says damage should later affect movement and power.

The character has one material and one mesh, and the physics asset splits the body into 17 parts (pelvis, three spine bodies, head, and each upper arm, forearm, hand, thigh, calf and foot). Hits already arrive with the body part they struck.

## Decision

- **Where damage lives:** damage is stored per body part (each body of the physics asset).
- **What adds to it:** every hit that lands adds to the part it struck, by how hard it landed. That is the velocity change the hit gave the character, after the guard took its share.
- **What it looks like:** the whole part darkens toward red, then purple, as its damage builds. A part hit twice is darker than a part hit once.
- **How long it lasts:** damage lasts until the characters are reset (a playground reset or a new round) and does not fade.
- **Effect on play:** none for now. Damage changes nothing about movement or strike power, but it is stored where those can read it later.
- **Turning it off:** a Show bruises setting hides the bruises. The damage is still kept.

## Consequences

- There is now one damage store per character (`UCSDamageComponent`) that later work builds on: weaker limbs, gore, a damage readout.
- The bruise is spread over the mesh by its skin weights, so it follows the part and fades across a joint instead of ending in a hard line. A bruise covers the whole part, not the spot that was struck.
- **New requirements:**
  - The mesh's skin weights must be readable at runtime, so the character mesh has CPU access on. That costs a little memory per mesh.
  - Bruises reach the screen through vertex colours, so the skin material must read the vertex colour. A future realistic character and its material must keep both.
- How dark one hit makes a part is tuning (`BruiseFullSpeed`) and needs the owner's play-test.
- A hit that is blocked still bruises a little, by what got past the guard. A hit on a ragdolled character bruises too.
- Characters bumping into each other hard enough to count as a contact also bruise slightly.

## Alternatives

- **A spot at each impact point:** a bruise where the strike landed, darkening with hits nearby. Rejected for now: it needs painting into a texture per character, which is much more work and more risk. It can come later on top of the same per-part damage.
- **Region now, spots later as a planned step:** not chosen as the plan. Spots stay possible, but are not committed to.
- **Fading over a minute or two:** rejected. Bruises that stay make the state of a fight readable.
- **Permanent across resets:** rejected. A reset should give a clean start.
- **Weakening limbs now:** rejected for now. It changes balance and needs its own play-test. The stored damage keeps it possible.

## Links

- Open decision: OD-026 (Issue #89)
- Related: decision 0021 (realistic art direction, damage per body part, gore switch)
