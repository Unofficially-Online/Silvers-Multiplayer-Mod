/* IK and object reads: three read-only looks at one object, asked by the probe by runtime ID.
 * The skeleton's IK joints (gate.ik_joints), an object's words with portable keys (gate.object_words), and a
 * weapon's launch frame and arc check as X4 computes them for its target pick (gate.weapon_check).
 * Use them to see where two clients' guns or turrets part although their state looks equal.
 * Turn on: native_gate_ik_diag, native_gate_object_watch, native_gate_weapon_check (diagnostics, off).
 * Limits: weapon_check calls two of X4's getters on the UI thread; a fault answers "fault".
 * History: docs/native/history/ik_diag.md */

/* Entry points (Lua methods registered in core/gate.c; UI thread, called by tools/dev/native_gate_probe.lua).
 *   lua_ik_joints(runtime)                  IKJOINT, OBJECT_WATCH_IK, and PILOT_AIM_JOINTS in aim-script runs
 *   lua_object_words(runtime, off, n, via)  OBJECT_WATCH rows at the trace ticks
 *   lua_weapon_check(weapon, target)        WEAPON_CHECK rows at the trace ticks */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_ik_diag          diagnostic, off: the fixture ships' and weapons' joints at the trace ticks
 *   native_gate_object_watch     diagnostic, off: {{key, offset, count[, via]}, ...}
 *   native_gate_weapon_check     diagnostic, off: {{weapon key, target key}, ...}
 *   native_gate_pilot_aim_script test: scripted aim; logs the slot ships' weapon joints around it
 *   Status: none; the rows are the return values of the Lua calls, which the probe logs. */

/* Parts (diagnostics/traces/ik_diag/), in this order.
 *   joints.h         the skeleton's IK joints through the hot join's walk
 *   object_words.h   an object's words, pointers as portable keys, after up to four pointers
 *   weapon_check.h   launch point 0's frame and the arc check, called inside a fault guard */

#include "diagnostics/traces/ik_diag/joints.h"
#include "diagnostics/traces/ik_diag/object_words.h"
#include "diagnostics/traces/ik_diag/weapon_check.h"
