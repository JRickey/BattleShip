# Fighter animation regions outlive the scene arena

**Date:** 2026-12-22
**Status:** FIXED (port). Latent on the vanilla game: the stale state exists, no visible effect was reproduced.

## Root cause

Fighter animation (figatree) files are halfswapped when they load. `port_aobj_fixup.cpp` lists those regions in `sHalfswappedRanges`, and the animation and spline readers undo the halfswap on first use for any address inside one.

Nothing removed a region when its memory was reused. `port_taskman_evict_arena_caches` did not know about the list, and `port_aobj_event32_unhalfswap_reset` had no caller. A stage file loaded later at the address of an old animation could have native splines taken for halfswapped data, which swaps the halves of its floats and tokens.

## How it was found

A fork that adds Smash Remix characters had one crash while loading Board the Platforms, with `invalid/stale token 0xF8960100` in the log. That is the valid token `0x0100F896` with its halves swapped. There, an added character left up to 12 regions behind and the next stage read them 400 times or more. Mario, Samus, Link and Kirby also left up to 12 regions behind, but none of them was used in the runs measured.

## Fix

`port_aobj_evict_range` drops the regions that overlap a block of memory and every verdict cached for an address inside it. It runs when the arena is recycled and when a file that is not a figatree loads over the memory. Registering a region drops the ones it overlaps, which also covers the reload at the same base.

## Audit hook

Any port-side container keyed by a heap address has to be evicted in `port_taskman_evict_arena_caches` and on file load. `SSB64_SCENE_HEAP_FREE=1` hides this class of bug, because each arena is a new block and addresses do not repeat.
