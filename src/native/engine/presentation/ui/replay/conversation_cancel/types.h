/* Conversation cancel, part: the module's constants and its function type; it defines no variable and no
 * function. Included first by conversation_cancel.h. */

/* ---- X4 code: the cancel's entry, its menu-open call sites, its first bytes ---- */

#define CVC_ENTRY 0x1179b10u
#define CVC_HEAD 6u
#define CVC_SITES 5u
#define CVC_STUB 0x00u          /* on the page: mov rax,cvc_cancel; jmp rax */
#define CVC_TRAMPOLINE 0x20u    /* the entry's first two instructions, then on at +6 */
typedef unsigned char (*cvc_fn)(void *manager, unsigned char force);
