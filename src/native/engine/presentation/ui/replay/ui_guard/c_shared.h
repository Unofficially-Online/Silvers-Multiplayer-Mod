/* UI guard, part kept in C while the module is in Rust (rust.h includes it; the C build has the same in
 * entries.h, whose definition order the C build keeps): the generated table, the table pointer the tests
 * swap and the claiming neighbours read, and the empty text a refused call answers. */

#include "presentation/ui/replay/ui_guard_table.h"
_Static_assert(UIGUARD_ENTRIES <= UIGUARD_MAX, "ui guard table larger than its arrays");
static const uiguard_entry *uiguard_tab = uiguard_table;
static const char uiguard_empty[1] = "";
