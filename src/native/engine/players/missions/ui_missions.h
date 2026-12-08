/* UI missions: a player's mission and conversation clicks run on every PC, in order, as UI replay events.
 * X4's mission buttons and dialog choices reach MD at once, so a click would change only one PC's world.
 * The UI guard's hook captures the call on the clicking PC; every PC makes the same call later.
 * Turn on: native_gate_ui_replay families 'missions' and 'conversation' with native_gate_ui_guard (on).
 * Limits: one conversation manager per process; without missions per player only slot 1's calls run.
 * History: docs/native/history/ui_missions.md */

/* How it works.
 * Missions (op 0x48): five FFI exports the guard hooks. The capture sends which export, the cue as a
 * reference and the briefing's arguments; every PC calls the export at the apply, in the slot's scope.
 * Conversation (op 0x49): Lua C globals the replay's Lua core wraps by name, applied through the stock
 * function; the four without components are also captured here when a script calls them past the wrapper.
 * A cue travels as its ID and a check of its script's name: gone on a PC is the same everywhere, a check
 * that differs stops. The receipt holds the managers' counts, so a call that took on one PC only differs. */

/* Entry points (Lua surface: players/missions/ui_missions/ui_missions_lua.h).
 *   uimis_arm(number)          gate.ui_missions(): the probe, after gate.ui_replay and gate.ui_guard
 *   uimis_ready()              presentation/ui/replay/ui_replay.h: the replay's first pass, fail closed
 *   uimis_claim(index, ...)    presentation/ui/replay/ui_guard.h: a claimed entry called, UI thread
 *   uimis_event_ok(slot, ...)  presentation/ui/replay/ui_replay.h: ops 0x48 and 0x49, at capture and apply
 *   uimis_run(slot, ...)       gate.ui_missions_run(): one mission event's apply, every PC
 *   uimis_put_cue, uimis_resolve   gate.ui_missions_cue_ref() and _cue_resolve(): the Lua core's references
 *   uimis_cue, uimis_manager, uimis_conv_state   read by mission_owners, mission_waypoint, offer_discovery,
 *                              conversation_owner and others */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_ui_replay             the families 'missions' and 'conversation', on by default
 *   native_gate_ui_guard              needed, with the groups 'missions' and 'conversation' (default 'all')
 *   native_gate_missions_per_player   slots 2+ capture and apply missions in their own scope
 *   native_gate_conversation_slots    slots 2+ start and answer their own conversations
 *   Stop reason: the UI replay's (UIREP_STOP_REASON): ui_ref_mismatch, ui_missions.
 *   Status: uimis_status, one row; also the receipt part UIMIS_1 and the row UI_MISSIONS_STATE. */

/* Parts, in include order (each needs only the ones above it):
 *   players/missions/ui_missions/types.h     the module's types and constants (no variable, no function)
 *   players/missions/ui_missions/cues.h      cue references: read, check, put and resolve a cue by its ID
 *   players/missions/ui_missions/managers.h  X4's mission and conversation managers, read only
 *   players/missions/ui_missions/capture.h   capture: the UI guard's hook
 *   players/missions/ui_missions/apply.h     validation and the apply of a record
 *   players/missions/ui_missions/arming.h    pins and arming
 *   players/missions/ui_missions/status.h    rows, receipt and status */

#include "players/missions/ui_missions/types.h"

/* ---- Other modules' parts used here (defined behind this file) ---- */

/* Missions per player (players/missions/mission_owners.h): slots 2+ capture and apply in their scope. */
static int mpp_armed;
static int mpp_call_enter(unsigned k);
static int mpp_call_leave(unsigned k);
static int cvo_armed;
/* presentation/ui/replay/conversation_owner.h: may this slot act on the conversation (its owner). */
static int cvo_may(unsigned slot);

/* ---- Families, ops and wire numbers; X4's managers ---- */

static const struct {
    const char *name;
    unsigned rva;
} uimis_exports[UIMIS_KINDS] = {{"", 0},
                                {"AbortMission", 0x175860u},
                                {"SetActiveMission", 0x1b7010u},
                                {"MissionBriefingInteractButtonClicked", 0x1b49c0u},
                                {"StartBriefing", 0x1bbcb0u},
                                {"StopBriefing", 0x1bc9e0u}};
static const char *const uimis_conv_names[UIMIS_CONV_KINDS] = {"",
                                                               "StartConversationFromMenu",
                                                               "StartSubConversationFromMenu",
                                                               "ProceedFromMenu",
                                                               "ReturnFromMenu",
                                                               "CancelConversation",
                                                               "UnsuspendConversation",
                                                               "SelectDialogOption",
                                                               "SelectBackOption"};
static unsigned mdv_interaction_seq(int id); /* presentation/ui/menus/md_media.h */

/* ---- State ---- */

/* Arming: the UI thread, at gate.ui_missions. */
static uimis_call_fn uimis_fn[UIMIS_KINDS]; /* the exports: the image's, or a test's stand-ins */
static double (*uimis_lua_number)(void *L, int index); /* lua_tonumber, set by gate.ui_missions */
static int uimis_armed;
static const char *uimis_why = "-";
/* What the guard's hook captured, for gate.ui_missions_rows: the UI thread writes and reads. */
static uimis_row uimis_rows[UIMIS_RING];
static unsigned uimis_row_head, uimis_row_tail;
/* Counters of the status row: interlocked. */
static volatile LONG64 uimis_answers;
static volatile LONG64 uimis_captured[UIMIS_KINDS], uimis_conv_captured[UIMIS_CONV_KINDS], uimis_applied,
        uimis_gone, uimis_unmapped, uimis_rows_lost;

#include "players/missions/ui_missions/cues.h"
#include "players/missions/ui_missions/managers.h"
#include "players/missions/ui_missions/capture.h"
#include "players/missions/ui_missions/apply.h"
#include "players/missions/ui_missions/arming.h"
#include "players/missions/ui_missions/status.h"
