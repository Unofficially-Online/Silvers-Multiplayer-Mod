/* World census, kept C part: what stays C while the core has no SHA-256 stream (BCrypt reusable hashes), no
 * table allocated at a size known only at run time (VirtualAlloc of the item count), no file write and no
 * UTF-8 to UTF-16 conversion (CORE-REQUESTS.md "session/world_hash"). With the module in Rust the generated
 * rust.h includes this file: the parts below, in the C body's include order, see the Rust state under its C
 * names and call the Rust functions by their C names. */

#include <stdlib.h>
#include "session/world_hash/tables.h"
#include "session/world_hash/static.h"
#include "session/world_hash/table.h"
#include "session/world_hash/nav_index.h"
#include "session/world_hash/roots.h"
#include "session/world_hash/record.h"
#include "session/world_hash/nav.h"
