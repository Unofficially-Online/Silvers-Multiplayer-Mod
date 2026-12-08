/* Pilot stock: every slot flies through X4's own player control path, on every client, from its owner's keys.
 * The owner's client records the control ids X4 dispatches (and cursor steering, aim, view, triggers) in one
 * record per tick; every client replays each record at capture + delay through X4's own handlers.
 * Turn on: native_gate_pilot_stock = true and native_gate_pilot_stock_slots = 'all' (both defaults).
 * Limits: ids that act on one client only are refused; control options are held at the session's values.
 * History: docs/native/history/pilot_stock.md */

/* How it works.
 * Capture: on the owner's client X4's dispatchers hand each control id to pstk_dispatch, which records an
 * id of the replay set as (kind, id, value) instead of running it; presentation ids (camera, map) run here.
 * Replay: every client, in path_release of tick capture + delay, runs slot 1's record through X4's handlers
 * and slot k's in slot k's scope (its player as X4's player). A SPACE edge replays the simulation half of
 * X4's flight control switch; cursor steering and gun aim take the recorded values inside X4's calls. */

/* Entry points (callers in players/input/pilot_native.h unless named).
 *   pstk_dispatch(kind, map, id, value)   X4's input dispatch on this client, frame thread
 *   pstk_space(active)                    X4's SPACE edge on this client (also pilot_death, pilot_foot)
 *   pstk_cursor(controller)               X4's cursor steering in the PlayerController update, every client
 *   pstk_aim(...)                         X4: PlayerShootController's aim (vtable slot 21), frame thread
 *   pstk_capture(tick, out, length, why)  gate.pilot_stock_capture, pilot_bomb: step slot 6 of the capturer
 *   pstk_stage(slot, bytes, length, now)  gate.pilot_stock_apply, pilot_early: every slot's record
 *   pstk_frame(tick, why)                 every pass, in path_release, before the slots' replays
 *   pstk_slot_replay(k, now)              pilot_slots, pilot_foot_slots: in slot k's scope
 *   pstk_space_replay_slot(slot, ...)     the replay, pilot_death, pilot_slots: a replayed SPACE edge
 *   pstk_local_press / pstk_inject        pilot_stock_lua: scripted input for runs without people
 *   pstk_local_drain()                    every live pass: the scripted local keys
 *   pstk_settings_after_ui()              pilot_present: after X4's UI ran in a frame
 *   pstk_verdict / pstk_verdict_slot      other pilot modules: which ids ride the record
 *   pstk_encode / pstk_decode             the record codec; pstk_record_event: other modules add events
 *   pstk_frame_text / pstk_status         the receipt's PSTOCK_1 part; the status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_stock            true (default); needs pilot inputs with local controls parked
 *   native_gate_pilot_stock_slots      'all' (default): every slot is a stock slot (slots 2..N: pilot_slots)
 *   native_gate_pilot_capture_source   'stock' for every client (default): each captures its own slot
 *   native_gate_pilot_stock_script     scripted record ids for runs without people (off)
 *   native_gate_pilot_local_script     scripted local keys for runs without people (off)
 *   native_gate_pilot_capture          diagnostic: a PILOT_STOCK_CAPTURE row per captured record (off)
 * Stop: PSTK_STOP_REASON; the why is the window's stage ("stock_missing", "stock_foreign_handler", ...). */

/* Parts, in include order; each needs only the ones above it (pilot_stock_view.h, pilot_foot.h between).
 *   pilot_stock/shared.h        the record's format, X4's aim site, types, state, forward declarations
 *   pilot_stock/trigger_pick.h  the triggers and the camera pick a record carries, the stall mark
 *   pilot_stock/verdict.h       which ids ride the record, run locally or are refused; X4's allowed handlers
 *   pilot_stock/held.h          each slot's held inputs, released with a stop when the slot drops
 *   pilot_stock/record.h        the record's codec and the capture's event list
 *   pilot_stock/aim_sample.h    slot 1's aim of a frame in its ship's frame
 *   pilot_stock/capture.h       this tick's record on the capturing client; staging every slot's record
 *   pilot_stock/settings.h      the control options: in the receipt, held at the session's values
 *   pilot_stock/dispatch.h      this client's dispatch: handler walks, focus rule, local keys, pad axis
 *   pilot_stock/space.h         the SPACE edge on this client and its replay, the menu hold
 *   pilot_stock/cursor_aim.h    cursor steering and the guns' aim inside X4's calls
 *   pilot_stock/scripted.h      scripted input for runs without people
 *   pilot_stock/replay.h        the replay of every slot's record of a tick
 *   pilot_stock/status.h        the receipt part and the status row */

#include "players/input/input_times.h" /* where an input's time goes (INPUT_TIMES) */
#include "players/input/pilot_stock/shared.h"
#include "players/input/pilot_stock/trigger_pick.h"
#include "players/input/pilot_stock_view.h"
#include "players/on_foot/pilot_foot.h" /* slot 1 on foot: its ids and the FIRST_PERSON edge */
#include "players/input/pilot_stock/verdict.h"
#include "players/input/pilot_stock/held.h"
#include "players/input/pilot_stock/record.h"
#include "players/input/pilot_stock/aim_sample.h"
#include "players/input/pilot_stock/capture.h"
#include "players/input/pilot_stock/settings.h"
#include "players/input/pilot_stock/dispatch.h"
#include "players/input/pilot_stock/space.h"
#include "players/input/pilot_stock/cursor_aim.h"
#include "players/input/pilot_stock/scripted.h"
#include "players/input/pilot_stock/replay.h"
#include "players/input/pilot_stock/status.h"
