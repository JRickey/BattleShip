#pragma once

/**
 * port_aobj_fixup.h — per-stream un-halfswap for AObjEvent32 animation data.
 *
 * Fighter reloc files (`reloc_animations/FT*`, `reloc_submotions/FT*`) go
 * through portRelocFixupFighterFigatree at load time, which u16-halfswaps
 * every non-reloc u32 slot.  That is correct for AObjEvent16 figatree
 * data (u16 pairs packed into u32 slots) but corrupts AObjEvent32 u32
 * bitfield commands — opcode lands in bits 9-15 instead of 25-31 and
 * flags splits across the halfswap boundary in a way no bitfield can
 * express.
 *
 * The file contains both stream types, and at load time we can't tell
 * which token targets which kind of stream (the choice is runtime, via
 * fp->anim_desc.flags.is_anim_joint per motion).  So the fix is lazy:
 * the first time an EVENT32 reader touches a stream, we walk it from the
 * head, un-halfswap each data u32 in place, skip token slots, and record
 * the head in a visited set so subsequent passes are no-ops.
 *
 * Callers: gcParseDObjAnimJoint and gcParseMObjMatAnimJoint in
 * src/sys/objanim.c (at function entry, wrapped in #ifdef PORT).
 *
 * The head is passed as void* so the header has no game-type dependency.
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Walk an AObjEvent32 stream starting at @p head, un-halfswapping every
 * data u32 encountered (command words, flag words, f32 payloads) until
 * the End opcode (0) or a stream-terminating Jump/SetAnim.  Token slots
 * inside Jump/SetAnim/SetInterp events are left alone (the reloc chain
 * already wrote native u32 token indices into those).  Jump and SetAnim
 * targets are walked recursively.  Idempotent via an internal visited
 * set — calling on an already-walked head is a no-op.
 *
 * Safe on NULL.  Aborts with a warning log on unrecognised opcodes
 * (≥24) or if a per-stream step limit is exceeded.
 */
void port_aobj_event32_unhalfswap_stream(void *head);

/**
 * Register a memory region (from a fighter-figatree reloc file) that was
 * u16-halfswapped at load time.  The walker refuses to touch pointers
 * outside any registered region — protects against accidentally
 * un-halfswapping data that was never halfswapped in the first place
 * (e.g. EVENT32 streams in non-fighter files, or EVENT16 streams whose
 * bytes happen to be walked by mistake).  Called from lbreloc_bridge.cpp
 * after portRelocFixupFighterFigatree.
 */
void port_aobj_register_halfswapped_range(void *base, unsigned long size);

/**
 * Forget the registered regions that overlap [base, base + size) and every
 * fixup verdict cached for an address inside it.  Called when the scene
 * arena is recycled and when a file that is not a figatree is loaded over
 * the memory: a region that outlives its file makes the fixups un-halfswap
 * native data that lands there.
 */
void port_aobj_evict_range(const void *base, unsigned long size);

/**
 * Returns 1 if @p lies in any registered halfswapped range, 0 otherwise.
 * Used by ftkey.c to decide whether a FTKeyEvent stream needs runtime
 * Vec2b byte-swap compensation (stick operand halfwords).
 */
int port_aobj_is_in_halfswapped_range(const void *p);

/**
 * Idempotency tracking for one-shot in-place fixups on figatree-loaded
 * memory (e.g. the spline-data un-halfswap in src/sys/interp.c).  The
 * fixup callee passes the data pointer it is about to mutate; this
 * returns 1 if the pointer was already visited (= skip the fixup) or 0
 * if newly recorded (= proceed with the fixup).
 *
 * The visited set is automatically scrubbed inside
 * port_aobj_register_halfswapped_range whenever a new range is added,
 * so that figatree-heap reloads (same address, fresh halfswapped bytes)
 * trigger a fresh fixup pass.  See docs/bugs/spline_interp_block_halfswap_2026-04-25.md
 * and project_fixup_idempotency_heap_reuse for the failure mode.
 */
int port_aobj_unhalfswap_visit(const void *p);

#ifdef __cplusplus
}
#endif
