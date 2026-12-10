/* UI construct: a player's station plan becomes one record, committed on every client at one tick.
 * The station editor's confirm is captured with the whole edited sequence in a portable form; at the apply
 * every client rebuilds it and runs X4's own commit path. The construction ID counter stays the same on
 * every client while players edit. Part of the UI build family (ui_build.h).
 * Turn on: the build family of native_gate_ui_replay (on in every session; stops as the replay does).
 * Limits: at most 200 entries per plan; a plan made against another base or plot is skipped everywhere.
 * History: docs/native/history/ui_construct.md */

#ifndef X4MP_RUST_UI_CONSTRUCT /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * The confirm (SetConstructionSequenceFromConstructionMap) is a claim of the build family. At the capture the
 * construction map's sequence becomes a record: per entry its ID, names, predecessor, transform bits, flags
 * and loadout, plus the station's planned sequence's fingerprint and the plot as the base. At the apply every
 * client checks the base, resolves the names and walks X4's own commit path; the planned sequence's new
 * fingerprint joins the batch hash. The ID counter is put back at the edges of this client's UI work. */

/* Entry points (in presentation/ui/menus/ unless named;
 * the Lua surface is presentation/ui/menus/ui_construct/ui_construct_lua.h).
 *   uicons_plan_out(w, container, holomap)  ui_build.h, the capture of the confirm claim's 'Q' argument
 *   uicons_gplan(r), uicons_rx_base()       ui_build.h, a batch record at check and run, and its row
 *   uicons_apply(slot, container, ...)      ui_build.h, the claim's apply inside the slot's faction scope
 *   uicons_script_plan(container, spec, why)  gate.ui_build_plan (ui_build's Lua surface), a scripted plan
 *   uicons_is(), uicons_planned(), uicons_entries(), uicons_fingerprint()
 *                                           ui_build's Lua surface, a read
 *   uicons_cid_ui(enter)                    presentation/ui/replay/ui_replay.h, a UI move's start and end
 *   uicons_cid_probe(on)                    gate.runtime_ids_probe, the probe frame's edges
 *   uicons_cid_counter()                    ui_build.h, the receipt's :C part
 *   uicons_pins(), uicons_bind_image(), uicons_reset()  ui_build.h, at arming */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_ui_replay          the build family, in every session's families
 *   native_gate_ui_build_script    'plan': scripted plans for runs without people (test key)
 * A capture that does not hold is refused there; a fault at the apply stops the replay: UIREP_STOP_REASON. */

/* Parts, in include order (each needs only the ones above it):
 *   presentation/ui/menus/ui_construct/types.h    X4's layouts and functions, the record's limits, the types
 *   presentation/ui/menus/ui_construct/sites.h    the pins; the state
 *   presentation/ui/menus/ui_construct/reads.h    reads of X4: names, connections, sequences, fingerprints
 *   presentation/ui/menus/ui_construct/capture.h  the confirm's sequence as one record (the claim's 'Q')
 *   presentation/ui/menus/ui_construct/decode.h   the record at the apply: the decoded plan
 *   presentation/ui/menus/ui_construct/commit.h   the commit, following X4's own; the apply
 *   presentation/ui/menus/ui_construct/arming.h   the construction ID counter; pins, binding, reset */

#include "presentation/ui/menus/ui_construct/types.h"
#include "presentation/ui/menus/ui_construct/sites.h"
#include "presentation/ui/menus/ui_construct/reads.h"
#include "presentation/ui/menus/ui_construct/capture.h"
#include "presentation/ui/menus/ui_construct/decode.h"
#include "presentation/ui/menus/ui_construct/commit.h"
#include "presentation/ui/menus/ui_construct/arming.h"
#else
#include "presentation/ui/menus/ui_construct/rust.h"
#endif
