/* Player settings, part: X4's three readers in C (paint theme, clothing theme, ware illegal)
 * and the getters' faction ID argument; any thread, the same world gives the same answer. */

/* ---- The readers: any thread; the same world gives the same answer everywhere ---- */

/* 0x6d83b0: the paint theme `object` gets for `faction` (NULL none). */
static void *pss_paint_for(unsigned char *object, void *faction) {
    unsigned k = pss_slot_of(faction);
    void *theme = NULL;
    if (k) {
        InterlockedIncrement64(&pss_reads_slot[0]);
        theme = pss_load_ptr(pss_live(k, PSS_AT_PAINT));
        if (theme) {
            return theme;
        }
    } else if (pss_is_player(faction)) {
        const unsigned char *own = pss_canonical(PSS_AT_PAINT);
        if (pss_swap_slot) {
            InterlockedIncrement64(&pss_reads_player[0]);
        } else {
            InterlockedIncrement64(&pss_reads_stock[0]);
        }
        if (own && (theme = pss_load_ptr(own))) {
            return theme;
        }
    } else {
        InterlockedIncrement64(&pss_reads_stock[0]);
    }
    unsigned char *props = pss_fn.macro_props(pss_load_ptr(object + 0x60));
    return pss_load_ptr(props + 0x7c0);
}
/* 0x6bf530's choice: 0 X4's own path, 1 the NPC macro's default theme, else the theme. */
static uintptr_t pss_clothing_for(void *npc, void *faction) {
    (void)npc;
    unsigned k = pss_armed ? pss_slot_of(faction) : 0;
    void *theme;
    if (k) {
        InterlockedIncrement64(&pss_reads_slot[1]);
        theme = pss_load_ptr(pss_live(k, PSS_AT_CLOTHING));
        return theme ? (uintptr_t)theme : 1u;
    }
    if (pss_swap_slot && pss_is_player(faction)) {
        const unsigned char *own = pss_canonical(PSS_AT_CLOTHING);
        InterlockedIncrement64(&pss_reads_player[1]);
        theme = own ? pss_load_ptr(own) : NULL;
        return theme ? (uintptr_t)theme : 1u;
    }
    InterlockedIncrement64(&pss_reads_stock[1]);
    return 0;
}
/* 0x8fa710: ware illegal to `faction`, a licence `holder` may make it legal. */
static uint64_t pss_illegal_to(unsigned char *ware, void *faction, void *holder) {
    int illegal;
    if (!faction) {
        illegal = pss_load_ptr(ware + PSS_WARE_LIST + 0x18) != NULL;
    } else {
        unsigned k = pss_slot_of(faction);
        if (k) {
            InterlockedIncrement64(&pss_reads_slot[2]);
            illegal = pss_vec_has(pss_live(k, PSS_AT_WARES), 4, 0x20, 0x28, ware);
        } else if (pss_is_player(faction)) {
            const unsigned char *own = pss_canonical(PSS_AT_WARES);
            if (pss_swap_slot) {
                InterlockedIncrement64(&pss_reads_player[2]);
            } else {
                InterlockedIncrement64(&pss_reads_stock[2]);
            }
            illegal = own ? pss_vec_has(own, 4, 0x20, 0x28, ware) : 0;
        } else {
            InterlockedIncrement64(&pss_reads_stock[2]);
            illegal = pss_vec_has(ware + PSS_WARE_LIST, 2, 0x10, 0x18, faction);
        }
    }
    if (!(ware[PSS_WARE_FLAGS] & 2) && !illegal) {
        return 0;
    }
    uint32_t type = 0;
    memcpy(&type, ware + PSS_WARE_LICENCE, 4);
    if (!type || !holder) {
        return 1;
    }
    return pss_fn.has_licence(holder, type, faction) ? 0 : 1;
}
/* The getters by faction ID: "player" in a menu of this client's slot, the view or the presentation open on
 * the UI thread, is this slot's faction. */
static const char *pss_faction_arg(const char *id) {
    char head[7];
    if (!pss_armed || !id || !pss_swap_slot || pss_swap_kind[0] == PSS_K_APPLY || !pss_own_id[0] ||
        GetCurrentThreadId() != ui_thread) {
        return id;
    }
    if (!read_local(id, head, 7) || memcmp(head, "player", 7)) {
        return id;
    }
    InterlockedIncrement64(&pss_rewrites);
    return pss_own_id;
}
