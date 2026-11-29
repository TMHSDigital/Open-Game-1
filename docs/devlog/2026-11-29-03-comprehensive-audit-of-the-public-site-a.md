---
id: 2026-11-29-03
date: 2026-11-29
goal: "Comprehensive audit of the public site and README: stale captures and content"
start_sha: 93df605381ba63f574d4bcbe2be13b2155b826b3
end_sha: 9771686ea61d41cae93954d9362ee8c03f1b5ef9
decisions: []
cameras: [char-front, char-side, char-three-quarter, fp-look-down, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-11-29-03: Comprehensive audit of the public site and README: stale captures and content

## Narrative

The site's "latest shots" and the whole gallery still showed the white mannequin that the realistic body replaced on 2026-11-27 (#97). An audit of the live site found why: no session since 2026-11-26 had taken fixed-camera captures, because `og session end` only captures when asked and nothing checked. The rest of the site held up: all 69 pages, 200 images and files, and 101 outside links load, and the text matches the build after the morning's fixes. This session captures all 19 cameras again, so the home page and the gallery show the realistic fighters, and `og session end` now refuses to end a session that changed the game (its source, plugins or content) without captures, unless the owner waives it. The sessions from 2026-11-27 to this morning stay without stills; that gap in the gallery cannot be filled after the fact. One camera, fp-look-down, now sits inside the realistic body's head and shows it from within; it needs a new spot or the player's own view. Next: #90 and #91 from the audit.

## Changes

- 3038d24 fix: session end refuses a game change without captures (#97)
- 9771686 docs: README status for session 2026-11-29-03

## Decisions touched

_None._

## Captures

![char-front](media/2026-11-29-03/char-front.webp)
![char-side](media/2026-11-29-03/char-side.webp)
![char-three-quarter](media/2026-11-29-03/char-three-quarter.webp)
![fp-look-down](media/2026-11-29-03/fp-look-down.webp)
![fp-owner-ahead](media/2026-11-29-03/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-11-29-03/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-11-29-03/fp-owner-pitch-60.webp)
![gym-lane](media/2026-11-29-03/gym-lane.webp)
![gym-ledges](media/2026-11-29-03/gym-ledges.webp)
![gym-overview](media/2026-11-29-03/gym-overview.webp)
![gym-physics-boxes](media/2026-11-29-03/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-11-29-03/gym-ragdoll.webp)
![gym-ramps](media/2026-11-29-03/gym-ramps.webp)
![gym-stairs-gaps](media/2026-11-29-03/gym-stairs-gaps.webp)
![plane-overview](media/2026-11-29-03/plane-overview.webp)
![stage-closeup](media/2026-11-29-03/stage-closeup.webp)
![stage-overview](media/2026-11-29-03/stage-overview.webp)
![tp-owner-front](media/2026-11-29-03/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-11-29-03/tp-owner-shoulder.webp)

## Clip

_No clip._
