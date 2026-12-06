---
id: 2026-12-06-01
date: 2026-12-06
goal: "Play-tests record from the engine, so the window can be covered while they run"
start_sha: badd891eaa438437b59786d66bc10dee2fab4181
end_sha: 16914f181dad46bfd4ae57f32ba04143149700be
decisions: []
cameras: [char-front, char-side, char-three-quarter, fp-owner-ahead, fp-owner-look-down, fp-owner-pitch-60, gym-lane, gym-ledges, gym-overview, gym-physics-boxes, gym-ragdoll, gym-ramps, gym-stairs-gaps, plane-overview, stage-closeup, stage-overview, tp-owner-front, tp-owner-shoulder]
clip: null
---

# 2026-12-06-01: Play-tests record from the engine, so the window can be covered while they run

## Narrative

Scripted play-tests used to film the game window from the desktop, so the window had to stay on top and uncovered for the whole run and the machine could not be used meanwhile. The game now records itself: a new recorder (`FCSPlaytestRecorder`) reads every frame back from the game's own back buffer and writes it as a JPEG, on a fixed time step (`-Deterministic -fps=30`), with the window rendered off screen and no sound. Every play-test event carries `rec_s`, its time in the recording, and `playtest.ps1` turns the frames into the same clips, contact sheets and summary as before. The whole set of scenarios (95 segments, 46 checks) played and passed this way, recorded without a missed frame, and took 157 s of wall time for 386 s of game. `-Visible` shows the window, and `-Capture Screen` keeps the old desktop capture.

Two things turned up along the way. The run director timed the delay before a run's results on the wall clock, so under a fixed time step it opened after 2.8 s of game time instead of 1 s; it now uses the world's undilated clock, which is the same for a player. In a Shipping package the game viewport is not ready when the play-test begins, so the recorder now retries through the warm-up and, if it still cannot record, writes the reason into the play-test's events, since a Shipping game keeps no log.

Sound was tried and left out. With the engine's non-realtime audio renderer (`-DeterministicAudio`) the recording held every hit sound but at about a quarter of its length, even when stepping the renderer by hand one frame at a time, so the play-test runs with `-nosound` for now; that belongs to issue #146. The release run also hit one failure of `CombatSimulator.CS.Weapons.Holding` in the full suite, which passed five times on its own and on the retry, so it looks order-dependent. The packaged cook also warns that the weapon material `M_Weapon` fails to compile and falls back to the default material. Build 0.1.33 is live on the development branch. Next: the play-test issues filed today (#141 to #147), which can now run without taking over the machine.

## Changes

- e69a911 feat: play-tests record themselves off screen
- aa89958 fix: play-test recorder starts once the Shipping window is ready
- 12222eb chore: release 0.1.33
- 16914f1 docs: record Steam build 0.1.33 (BuildID 27188558)

## Decisions touched

_None._

## Captures

![char-front](media/2026-12-06-01/char-front.webp)
![char-side](media/2026-12-06-01/char-side.webp)
![char-three-quarter](media/2026-12-06-01/char-three-quarter.webp)
![fp-owner-ahead](media/2026-12-06-01/fp-owner-ahead.webp)
![fp-owner-look-down](media/2026-12-06-01/fp-owner-look-down.webp)
![fp-owner-pitch-60](media/2026-12-06-01/fp-owner-pitch-60.webp)
![gym-lane](media/2026-12-06-01/gym-lane.webp)
![gym-ledges](media/2026-12-06-01/gym-ledges.webp)
![gym-overview](media/2026-12-06-01/gym-overview.webp)
![gym-physics-boxes](media/2026-12-06-01/gym-physics-boxes.webp)
![gym-ragdoll](media/2026-12-06-01/gym-ragdoll.webp)
![gym-ramps](media/2026-12-06-01/gym-ramps.webp)
![gym-stairs-gaps](media/2026-12-06-01/gym-stairs-gaps.webp)
![plane-overview](media/2026-12-06-01/plane-overview.webp)
![stage-closeup](media/2026-12-06-01/stage-closeup.webp)
![stage-overview](media/2026-12-06-01/stage-overview.webp)
![tp-owner-front](media/2026-12-06-01/tp-owner-front.webp)
![tp-owner-shoulder](media/2026-12-06-01/tp-owner-shoulder.webp)

## Clip

_No clip._
