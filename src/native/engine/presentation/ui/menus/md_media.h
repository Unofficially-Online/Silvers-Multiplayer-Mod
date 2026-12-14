/* MD media: a mission's picture on the target monitor starts in the simulation, shown on its owner's screen.
 * X4 left a call's picture to each client's UI, and the dialogue waits for its start, so clients parted
 * and every player saw every call. Here every client starts it at one tick; only the owner's monitor
 * draws it. Conversation faces and notification questions follow the same rule.
 * Turn on: native_gate_md_media (on in every session; needs the pilot slots' near page).
 * Limits: a joiner during a call gets no picture. Players 2+ answer a question only with conversation owners.
 * History: docs/native/history/md_media.md */

#ifndef X4MP_RUST_MD_MEDIA /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * PlayCutsceneAction's target-monitor branch only makes a Notification; X4 leaves its picture to each UI.
 * Here the notification the action made starts its cutscene at once on every client, as the UI's
 * StartCutscene would, owned by the slot whose cue made it. Four UI functions answer here first: another
 * player's notification never reaches this client's monitor, and no UI starts or stops one of ours.
 * A timeout ends it at one tick everywhere. A conversation's face starts the same way, owned by the
 * conversation's owner. */

/* Entry points (callers in core/gate.c unless named; the Lua surface is
 * presentation/ui/menus/md_media/md_media_lua.h).
 *   mdv_arm()                   gate.md_media(1): the probe, before the first tick; again after a UI reload
 *   mdv_frame()                 gate.md_media_frame(): once per step in the probe's frame, every client
 *   mdv_answer(seq)             gate.md_media_answer(seq): the apply of a captured answer, every client
 *   mdv_question()              gate.md_media_question(): the bots, the newest question here
 *   mdv_interaction_seq(id)     players/missions/ui_missions.h: the capture of a player's answer
 *   mdv_status(out, capacity)   gate.md_media_status(): the MD_MEDIA_STATUS row
 *   mdv_restore()               at the stop
 *   mdv_action(node, exec, frame)  called by X4: PlayCutsceneAction's vtable slot 3, in MD frames
 *   mdv_make(self)              called by X4: the action's constructor call, through the near page
 *   mdv_conv_add(note, ...)     called by X4: the conversation's add call, through the near page
 *   mdv_live(), mdv_ui_cutscene(), mdv_ui_keep(), mdv_ui_note()  the Lua surface's mdv_lua_* hooks of the UI
 *   mdv_armed                   read by presentation/ui/menus/md_fullscreen.h */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_md_media   default on; needs native_gate_pilot_stock_slots
 * No stop reason: it refuses at arming. The conversation's picture stays the UI's when Move differs. */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/ui/menus/md_media/types.h    X4 code it needs (addresses, pins, stubs), the module's types
 *   presentation/ui/menus/md_media/table.h    UI entries, render target names, the state, the picture table
 *   presentation/ui/menus/md_media/start.h    a picture starts: the action's hook, a conversation's add
 *   presentation/ui/menus/md_media/answers.h  the UI's four functions answer here; a question's answer
 *   presentation/ui/menus/md_media/install.h  pins, arm, install, uninstall, restore
 *   presentation/ui/menus/md_media/frame.h    per step: upkeep, timeouts, the displayed ID; the status row */

#include "presentation/ui/menus/md_media/types.h"
#include "presentation/ui/menus/md_media/table.h"
#include "presentation/ui/menus/md_media/start.h"
#include "presentation/ui/menus/md_media/answers.h"
#include "presentation/ui/menus/md_media/install.h"
#include "presentation/ui/menus/md_media/frame.h"
#else
#include "presentation/ui/menus/md_media/rust.h"
#endif
