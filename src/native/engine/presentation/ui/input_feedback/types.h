/* Input feedback, part: the worker's pinned head, tests and entries, its prototype and the row type the
 * module and its tests share. */

#define IFB_WORKER 0x1257ca0u
#define IFB_HEAD_SIZE 0x29u
#define IFB_FIRST 5u /* mov [rsp+0x10],rbx: the trampoline's copy */
#define IFB_MANAGER 0x6cf1890u
#define IFB_STATE 0x100u /* the manager's state: 2 or 4 text, 3 or 4 voice */
#define IFB_STUB 0x00u /* on the page: mov rax,ifb_worker; jmp rax */
#define IFB_TRAMPOLINE 0x20u /* the first instruction, then on at +5 */
#define IFB_ROWS 64u
static const unsigned char ifb_head[IFB_HEAD_SIZE] = {
        0x48, 0x89, 0x5c, 0x24, 0x10, 0x44, 0x89, 0x4c, 0x24, 0x20, 0x48, 0x89, 0x4c, 0x24,
        0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8d,
        0x6c, 0x24, 0x80, 0x48, 0x81, 0xec, 0x80, 0x01, 0x00, 0x00, 0x45, 0x8b, 0xe0};
static const struct {
    unsigned rva, n;
    unsigned char bytes[6];
} ifb_tests[5] = {
        {0x1257e79u, 4, {0x41, 0x83, 0xfc, 0x02}}, /* cmp r12d,2: the ticker */
        // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    {0x1257f59u,4,{0x41,0x83,0xfc,0x03}},               /* cmp r12d,3: the HUD's line */
    {0x1257fe6u,4,{0x41,0x83,0xf9,0x02}},               /* cmp r9d,2: the voice option */
    {0x1257cd2u,6,{0x8b,0x81,0x00,0x01,0x00,0x00}},     /* mov eax,[rcx+0x100]: the state, before the text */
    {0x1257fd8u,6,{0x8b,0x81,0x00,0x01,0x00,0x00}}};    /* the same before the voice */
static const unsigned ifb_entry_calls[3]={0x12579fcu,0x1257adcu,0x1257c6bu};   /* in 0x1257950, 0x1257a20, 0x1257b00 */
// clang-format on
typedef void (*ifb_worker_fn)(void *manager, int line, int text, int voice, void *data, float value);
#define IFB_TEST_COUNT (sizeof(ifb_tests) / sizeof(ifb_tests[0]))
#define IFB_ENTRY_CALL_COUNT (sizeof(ifb_entry_calls) / sizeof(ifb_entry_calls[0]))
typedef struct {
    uint64_t tick;
    uint32_t site, caller;
    int32_t line;
    uint8_t owner, kind, text, voice, state, drew;
} ifb_row_t;
