/* Order drag, part kept in C in both builds: the entry's first bytes and its five callers, which the tests
 * read (presentation/ui/menus/tests/test_order_drag.h). */

static const unsigned char odrag_head[5] = {0x4c, 0x89, 0x4c, 0x24, 0x20}; /* mov [rsp+0x20],r9 */
static const uint32_t odrag_callers[5] = {0x1f72abu, 0x1f8347u, 0xdbf08fu, 0xded1aeu, 0x1077533u};
