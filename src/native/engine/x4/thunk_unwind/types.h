/* ---- Recipes ---- */

/* One per slot whose copied prologue moves the stack: the slot, the prefix's length, and the unwind info that
 * thunk_emit writes into the slot at info_offset. */
typedef struct {
    unsigned offset, prefix_size, info_offset, info_size;
    unsigned char info[20];
} thunk_unwind_recipe;
