/* Speech local: a spoken line is heard on the client of the player it is about, and nowhere else.
 * X4 speaks for one player, so every client played player 1's comm chatter and a joiner replayed the past.
 * Each client mutes a line's voice during a joiner's catch-up, away from player 1's sector, and for a line
 * another player owns (mission or conversation). Subtitles and line cuts follow the owner.
 * Target name readouts are off in sessions because local mouse steering can change the speech queue.
 * Turn on: native_gate_speech_local (on in every session; needs native_gate_speak_timer; its stop 139).
 * Limits: only the voice and its subtitle differ per client; lines and timers stay simulation state.
 * History: docs/native/history/speech_local.md */

#ifndef X4MP_RUST_SPEECH_LOCAL /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * The answer (mute or play) sits in the speak timer's mute site in SpeakNextLine. Once per step the probe's
 * frame decides it from where this client's player is; an MD frame of a cue a player owns holds that owner's
 * answer for its length. A line's speaker is noted with its owner when the line is requested, and
 * SpeakNextLine's four calls (spl_next) start an owned speaker's line with its owner's answer. Once those
 * four are hooked the site is lazy: it takes the answer only where a line starts, at an owned frame's end and
 * once per step. */

/* Entry points (callers in core/gate.c unless named;
 * the Lua surface is presentation/ui/speech_local/speech_local_lua.h).
 *   spl_arm()                      gate.speech_local: before the first tick, after the speak timer
 *   spl_frame()                    gate.speech_local_frame: once per step in the probe's frame; installs the
 *                                  line hooks once, then decides the step's answer
 *   spl_restore()                  at the stop, before the speak timer's own restore
 *   spl_status(out, capacity)      gate.speech_local_status: SPEECH_LOCAL (input_feedback's part follows)
 *   spl_rows_text(out, capacity)   gate.speech_local_rows: the SPEECH_* rows
 *   spl_owner_enter(k), _leave()   players/missions/mission_owners.h: around every owned MD frame
 *   spl_conv_note(id, slot)        gate.speech_conv_note: the apply of a player's conversation start
 *   spl_queue_note(data)           determinism/scripts/npc/npc_enqueue.h, when its hook holds the request
 *   spl_input_owner                presentation/ui/input_feedback.h, around its worker
 *   spl_queue, spl_next, spl_option, spl_pick, spl_cut, spl_first_same, spl_finish
 *                                  called by X4 through the slots' near page */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_speech_local   default on; needs native_gate_speak_timer, whose stop reason (139) and
 *                              mute site it shares */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/ui/speech_local/types.h      the constants and types of every part
 *   presentation/ui/speech_local/state.h      the answer, the speakers, the line hooks' state
 *   presentation/ui/speech_local/mute.h       the step's answer on the mute site, owned MD frames
 *   presentation/ui/speech_local/subtitles.h  X4's subtitle picker without the lines started muted
 *   presentation/ui/speech_local/rows.h       the ring of SPEECH_* rows
 *   presentation/ui/speech_local/owners.h     speakers' owners: the notes, the request's hook, the readout
 *   presentation/ui/speech_local/cut.h        one line at a time per player: the cut, the first walk
 *   presentation/ui/speech_local/lines.h      line starts, line ends and duration changes
 *   presentation/ui/speech_local/control.h    arm, frame, restore, status
 * C kept while the module moves to Rust: speech_local/c_shared.h (the catch-up test, from state.h) and
 * speech_local/c_kept.h (from lines.h: the near page's writes, the line end's entry). */

#include "presentation/ui/speech_local/types.h"
#include "presentation/ui/speech_local/state.h"
#include "presentation/ui/speech_local/mute.h"
#include "presentation/ui/speech_local/subtitles.h"
#include "presentation/ui/speech_local/rows.h"
#include "presentation/ui/speech_local/owners.h"
#include "presentation/ui/speech_local/cut.h"
#include "presentation/ui/speech_local/lines.h"
#include "presentation/ui/speech_local/control.h"
#else
#include "presentation/ui/speech_local/rust.h"
#endif
