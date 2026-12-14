/* Keep one table of the selected hook addresses. The Rust writer takes only the selected callbacks. */
typedef struct {
    int (*valid)(const thunk_recipe *);
    const thunk_unwind_recipe *(*unwind)(unsigned);
    size_t (*deadline)(unsigned char *, size_t, void *, void *, void *, void *);
    size_t (*ready)(unsigned char *, size_t, void *, void *);
} thunk_callbacks;
static const thunk_callbacks thunk_writers = {thunk_recipe_valid, thunk_unwind_at, npc_deadline_stub,
                                              npc_ready_stub};

void thunk_absolute_jump(unsigned char *out, void *target);
void thunk_r11_jump(unsigned char *out, void *target);
void thunk_clear_page(unsigned char *page);
void x4b5_finish_page(unsigned char *page, void (*finish)(unsigned char *));
int x4b5_emit_slot_at(unsigned char *out, const thunk_recipe *r, unsigned char *entry,
                      const thunk_callbacks *callbacks);
int x4b5_emit_slot(unsigned char *out, const thunk_recipe *r, const thunk_callbacks *callbacks);

static inline int thunk_emit_slot_at(unsigned char *out, const thunk_recipe *r, unsigned char *entry) {
    return x4b5_emit_slot_at(out, r, entry, &thunk_writers);
}
static int thunk_emit_slot(unsigned char *out, const thunk_recipe *r) {
    return x4b5_emit_slot(out, r, &thunk_writers);
}
static void thunk_finish_page(unsigned char *page) {
#ifdef WORLD_WAIT_ENTRY
    x4b5_finish_page(page, world_wait_prepare_thunk);
#else
    x4b5_finish_page(page, NULL);
#endif
}
