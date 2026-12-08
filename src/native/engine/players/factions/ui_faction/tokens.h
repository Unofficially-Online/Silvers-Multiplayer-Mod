/* UI faction, part: tokens: what a create answered, and X4's ID for it. */

/* ---- Tokens: what a create answered the menu, and X4's ID for it (every client the same) ---- */

static uifac_mapping uifac_map[UIFAC_TOKENS];
static unsigned uifac_map_count, uifac_map_next;
static int uifac_is_token(int32_t v) {
    return ((uint32_t)v & UIFAC_TOKEN_MASK) == UIFAC_TOKEN;
}
static void uifac_map_put(unsigned kind, uint32_t token, int32_t id) {
    uifac_mapping *e = &uifac_map[uifac_map_next];
    e->token = token;
    e->id = id;
    e->kind = (unsigned char)kind;
    uifac_map_next = (uifac_map_next + 1) % UIFAC_TOKENS;
    if (uifac_map_count < UIFAC_TOKENS) {
        ++uifac_map_count;
    }
    InterlockedIncrement64(&uifac_tokens_mapped);
}
static int uifac_map_find(unsigned kind, uint32_t token, int32_t *id) {
    for (unsigned i = 0; i < uifac_map_count; i++) {
        if (uifac_map[i].token == token && uifac_map[i].kind == kind) {
            *id = uifac_map[i].id;
            return 1;
        }
    }
    return 0;
}
