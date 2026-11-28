---
id: 2026-11-28-02
date: 2026-11-28
goal: "UX and quality-of-life pass (reticle with a setting, and more), and a README review with fresh screenshots"
start_sha: db521a377f88ed7c64a8e746958c056c82fd2390
end_sha: 8cbe013abd5c2752766c48cf7f6fa734dd082cf1
decisions: [OD-006, ADR-0021]
cameras: []
clip: null
---

# 2026-11-28-02: UX and quality-of-life pass (reticle with a setting, and more), and a README review with fresh screenshots

## Narrative

A quality-of-life pass, then the README. The Settings tab is now grouped as Look, Display, Audio and Game, and has five new settings. A reticle: a dot at the middle of the screen that turns warm when a strike would go for someone, shown only through the player's own camera while standing. Field of view. Camera shake strength, which scales the hit shake and turns it off at 0. Master volume. And pausing when the game window loses focus, which never fires in the editor, a play-test or the release start check. Tests cover the new rows and the rules for when the reticle shows and when losing focus pauses. The README's images still showed the old faceless mannequins. They were replaced with frames from a recorded play-test of this build: a front kick, the motion-captured cross to the head, and the opponent's punch landing. The website and the social-preview image use the same frames. The text no longer says there is no art direction or that all motion is stand-in clips. Art direction (OD-006), settled by decision 0021, came off the open questions. Build 0.1.20 went to development and the owner set it live on default, so the realistic fighters, the authored and motion-captured strikes, the guard and footwork, the hit feedback and the new settings are now on the public branch. Next comes the motion-captured hooks (#79), then capture for walking and the footwork.

## Changes

- 1d07e2b feat: reticle, field of view, camera shake, volume and focus pause settings
- 17f94c8 docs: README and site with current screenshots and status
- 828fb7c chore: release 0.1.20
- f9dc3bb docs: record Steam build 0.1.20 (BuildID 26995880)
- 536d715 docs: record Steam build 0.1.20 live on default
- 8cbe013 docs: README status for session 2026-11-28-02 (0.1.20 on default)

## Decisions touched

- OD-006
- ADR-0021

## Captures

_No captures._

## Clip

_No clip._
