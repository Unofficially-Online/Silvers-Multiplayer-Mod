/* Userdata view, kept C part: what stays C while the core has no C heap (the shadow's malloc'd keys and
 * values that tests read by pointer, the move's realloc'd key list), no export table entry rewrite
 * (ux_set_entry over X4's export directory) and no page of absolute jumps above the image (CORE-REQUESTS.md
 * "session/userdata"). With the module in Rust the generated rust.h includes this file: the parts below, in
 * the C body's include order, see the Rust state under its C names and call the Rust functions (udv_children,
 * udv_child, udv_pins, udv_document, the three export targets) by their C names. */

#include "session/userdata/shadow.h"
#include "session/userdata/move.h"
#include "session/userdata/exports.h"
