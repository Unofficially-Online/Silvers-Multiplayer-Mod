/* Faction present, part: what the C tests read of it in both builds: the pinned bytes' table and the three
 * entries' first instructions as X4 has them (the Rust module reads them through imports). */

/* The inlined lookup of GetNumAllFactionShips (table, anchor, root, key, left, right, the node's faction),
 * the id read of 0xafe073 (a short string's size test at +0x28, its text at +0x10). */
static const fpres_pin fpres_pin_table[] = {
        {0x198977u, 3, {0x48, 0x8b, 0x15}},
        {0x19897eu, 4, {0x48, 0x83, 0xc2, 0x10}},
        {0x198985u, 4, {0x48, 0x8b, 0x42, 0x08}},
        {0x198990u, 4, {0x4c, 0x39, 0x48, 0x20}},
        {0x198999u, 4, {0x48, 0x8b, 0x40, 0x08}},
        {0x19899fu, 4, {0x48, 0x8b, 0x40, 0x10}},
        {0x1989b9u, 4, {0x4c, 0x8d, 0x41, 0x30}},
        {0xafe073u, 9, {0x48, 0x83, 0x7a, 0x28, 0x10, 0x48, 0x8d, 0x42, 0x10}}};
#define FPRES_PINS (sizeof(fpres_pin_table) / sizeof(*fpres_pin_table))
static const unsigned char fpres_known_head[6] = {0x80, 0x79, 0x72,
                                                  0x00, 0x75, 0x5b}; /* the test for all, its jump to yes */
static const unsigned char fpres_info_head[6] = {0x40, 0x53, 0x48,
                                                 0x83, 0xec, 0x20}; /* push rbx; sub rsp,0x20 */
static const unsigned char fpres_cast_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x08}; /* mov [rsp+8],rbx */
/* Test hook: g_PlayerFaction's cell (its type has a nested volatile the Rust shell cannot spell). */
static void *volatile *(*fpres_cell_test)(void);
