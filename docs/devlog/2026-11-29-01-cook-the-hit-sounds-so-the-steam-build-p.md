---
id: 2026-11-29-01
date: 2026-11-29
goal: "Cook the hit sounds so the Steam build plays them (#96)"
start_sha: 6aec104c209a315165d3910fbadd2bc8697aa026
end_sha: 22d002e0e740c92134314d77d430b170ab04bb49
decisions: []
cameras: []
clip: null
---

# 2026-11-29-01: Cook the hit sounds so the Steam build plays them (#96)

## Narrative

A follow-up pass on the 2026-11-28 full audit found that the Steam build most likely played every hit silently. The game loads its CC0 hit sounds by paths built in code, which the cooker cannot see, and their folder was not in the always-cooked list, so no build since 0.1.15 carried them (#96). The play-tests and automation tests run in the editor on uncooked content, so they never noticed. The cooked asset registry showed it: no hit sounds in the 2026-11-28 cook, all 15 after the fix. The folder is now always cooked, the sounds are loaded once when play starts instead of during the first hits, and a new test fails if a hit sound ever leaves an always-cooked folder; all 140 tests pass. Build 0.1.24 carries the fix on the development branch; it reaches players when it is set live on default. The same audit filed six more issues (#90 to #95); next are the strike clip fallback (#90) and a buffer for strikes pressed during another one (#91).

## Changes

- f61d48b fix: cook the hit sounds so the Steam build plays them
- 875b5d9 chore: release 0.1.24
- f47ec13 docs: record Steam build 0.1.24 (BuildID 27012573)
- 22d002e docs: README status for session 2026-11-29-01 (0.1.24 on development)

## Decisions touched

_None._

## Captures

_No captures._

## Clip

_No clip._
