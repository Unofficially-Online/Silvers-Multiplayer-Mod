/* Conversation cancel, part kept in C in both builds (tests read it; the Rust reads it through imports): the
 * menu-open call sites and the entry's first bytes. */

static const unsigned cvc_sites[CVC_SITES] = {
        0x2d4863u,   /* Lua OpenMenu (0x2d46a0), the keep argument false */
        0x8c8593u,   /* 0x8c8550 (open a menu by name, the menu helper's own keep argument false) */
        0x8c86eeu, 0x8c88afu, 0x8c8c55u};   /* 0x8c85f0, the menu by name's own branches */
static const unsigned char cvc_head[CVC_HEAD] = {0x40, 0x53, 0x48,
                                                 0x83, 0xec, 0x30};   /* push rbx; sub rsp,0x30 */
