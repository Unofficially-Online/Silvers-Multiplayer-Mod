/* Character play: a person's animation start happens alike on every client and draws on a keyed word.
 * X4 starts a body's animation only once its character file is loaded, and draws from the frame's word,
 * so the loader thread's progress changed what each client drew. 'sync' loads missing files through X4's own
 * load first and keys the play's word; a person far from every player gets no character, the same everywhere.
 * Turn on: native_gate_character_play = 'sync' (on in every session, with native_gate_character_keep,
 * native_gate_character_near 9 and _near_activation 10). 'observe' writes rows only. Stop reason 188.
 * History: docs/native/history/character_play.md */

#ifndef X4MP_RUST_CHARACTER_PLAY /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c; the Lua surface is
 * presentation/render/character_play/character_play_lua.h).
 *   cplay_arm(mode)                gate.character_play(mode): MoveWorker, before the first admitted frame
 *   cplay_keep(on)                 gate.character_keep(on): before or after arming
 *   cplay_near_set(level)          gate.character_near(level): before or after arming
 *   cplay_near_activation_set(l)   gate.character_near_activation(level): before or after arming
 *   cplay_noload, cplay_view_pass  set by gate.character_play_noload and gate.character_view_loads
 *   cplay_check()                  every gate tick on the main thread: else stop CPLAY_STOP_REASON
 *   cplay_keep_frame(tick)         main thread between steps, the MoveWorker joined
 *   cplay_owned()                  the shared fingerprint check: our vtable entries still ours
 *   cplay_restore()                at the stop
 *   cplay_status(out, cap)         gate.character_play_status(): the CHARACTER_PLAY row
 *   cplay_row_text(i, out, cap)    gate.character_play_row(i): one CHARACTER_PLAY_ROW
 *   cplay_play, cplay_lookup       called by X4: the character manager's vtable slots 17 and 15
 *   cplay_overlay, cplay_idle      called by X4: slot 18, and BodyClass::Move's call of the idle draw
 *   cplay_activate                 called by X4: U::NPC's vtable slot 619, an NPC's activation */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_character_play              'sync' (default) | 'observe': rows only, no loads and no key
 *   native_gate_character_keep              default on: the assets loaded here stay resident
 *   native_gate_character_near              default 9: the attention level a body's Move or play needs
 *   native_gate_character_near_activation   default 10: the level an NPC's activation needs
 *   native_gate_character_play_noload       measurement: keys the plays but loads nothing (one client)
 *   native_gate_character_view_loads        A/B: client-local lookups load again
 * Stop reason CPLAY_STOP_REASON names why: slot_changed, object_changed, block_changed, loader, sync_timeout,
 * sync_queue, asset_entry, word or exception. */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/render/character_play/types.h    the X4 facts, the constants and the types
 *   presentation/render/character_play/state.h    the pins, the state, the near rule: who is asking
 *   presentation/render/character_play/loads.h    no loads, the keep-alive list, synchronous loads
 *   presentation/render/character_play/play.h     the play (slot 17) on its keyed word
 *   presentation/render/character_play/lookup.h   the instance lookup (slot 15), between steps, settings
 *   presentation/render/character_play/apart.h    the looks' draws apart (slot 18 and the idle draw)
 *   presentation/render/character_play/install.h  pins, arming, the tick check, restore
 *   presentation/render/character_play/rows.h     the CHARACTER_PLAY row and its rows */

#include "presentation/render/character_play/types.h"
#include "presentation/render/character_play/state.h"
#include "presentation/render/character_play/loads.h"
#include "presentation/render/character_play/play.h"
#include "presentation/render/character_play/lookup.h"
#include "presentation/render/character_play/apart.h"
#include "presentation/render/character_play/install.h"
#include "presentation/render/character_play/rows.h"
#else
#include "presentation/render/character_play/rust.h"
#endif
