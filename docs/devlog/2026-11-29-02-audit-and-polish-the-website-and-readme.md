---
id: 2026-11-29-02
date: 2026-11-29
goal: "Audit and polish the website and README"
start_sha: b4e1a79720d23cb98e67b0c35198a04400e759e7
end_sha: eade1d6aec84ee0cd823c5b762d5de15c4c9a75c
decisions: [ADR-0025, ADR-0026]
cameras: []
clip: null
---

# 2026-11-29-02: Audit and polish the website and README

## Narrative

An audit of the website and the README, and a round of fixes. The builds page had become hard to read: it showed the ledger's nine raw columns with full timestamps, which squeezed each build's notes into a one-word strip at the edge. It now shows the version, the Steam build, the commit, when the build was live on each branch (or "live now") and what changed, and on a phone each build is a short labelled block. The open questions on the decisions page link to their Issues. The home page had fallen behind the game: it still described punches as fists steered at a body (replaced by authored strikes in decision 0025), said there was no art yet, gave the hero kick the wrong number, and named only the development build. It now matches the README and names the build on each Steam branch. In the README, the long first bullet of "In the build" is split by topic, and the block is described with its two heights (decision 0026). Every page now has a canonical address. The release script no longer claims a new development build is also on the default branch after a promotion, which is how the README went wrong after the 0.1.24 upload. Nothing changed in the game, so there is no new Steam build. Next: the strike clip fallback (#90) and the strike input buffer (#91) from the audit.

## Changes

- 5c1a41f site: readable builds table, stacked on phones
- 45d875b site: decisions page links each open question to its Issue
- 5b80bcb site: home page matches the current build
- ba871de docs: README In the build split by topic, block covers two heights
- 0a169da site: canonical link on every page
- 97e1ec3 fix: release dev keeps the promoted build on default in the README
- eade1d6 docs: README status for session 2026-11-29-02

## Decisions touched

- ADR-0025
- ADR-0026

## Captures

_No captures._

## Clip

_No clip._
