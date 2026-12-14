/* ---- Recipe table ---- */

/* What a slot holds. */
enum thunk_kind {
    THUNK_JUMP,              /* a jump to our code */
    THUNK_POINTER,           /* our function's address, for an indirect call */
    THUNK_TRAMPOLINE,        /* X4's copied prologue, then a jump back into X4 */
    THUNK_PAIR,              /* the same, and at dispatch a jump to our code */
    THUNK_NESTED,            /* rcx = rdi, then a jump to our code */
    THUNK_DEADLINE,          /* the NPC deadline stub (determinism/scripts/npc/npc_deadline.h) */
    THUNK_READY,             /* the NPC ready stub (determinism/scripts/npc/npc_ready.h) */
    THUNK_UNWIND_TRAMPOLINE, /* TRAMPOLINE with an r11 jump back and unwind info (x4/thunk_unwind.h) */
    THUNK_UNWIND_PAIR,       /* PAIR, likewise */
    THUNK_ROTATION_FORWARD   /* r8 = rdi, r9 = r13, then a jump to our code */
};
/* A slot: where and how big, its kind, X4's entry (a 9.00 RVA) and its copied prologue, where the jump to our
 * code sits (dispatch), and our code. */
typedef struct {
    unsigned offset, size, kind, entry, prefix_size, dispatch;
    void *target;
    unsigned char prefix[15];
} thunk_recipe;
