/* Pilot native, kept C (both builds): the parts before pilot_stock.h: the routers and the cursor trampoline
 * (naked assembly) with the entry patches' table, the refusals, the predicates, 'native' mode's handlers and
 * the InputMapping walk. Part 2 of the port moves them into Rust. */

#include "players/input/pilot_native/routers.h"
#include "players/input/pilot_native/refusals.h"
#include "players/input/pilot_native/predicates.h"
#include "players/input/pilot_native/native_handlers.h"
#include "players/input/pilot_native/input_map.h"
