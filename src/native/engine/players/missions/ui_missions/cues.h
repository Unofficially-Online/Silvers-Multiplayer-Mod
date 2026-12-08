/* UI missions, part: cue references: read, check, put and resolve a cue by its ID. */

/* ---- Cue references ---- */

static int uimis_read(const void *from, void *to, size_t n) {
    return read_local(from, to, n);
}
/* The MD cue with this ID in the universe ID map, NULL when the ID names no cue. */
static unsigned char *uimis_cue(uint64_t id) {
    void *map = NULL;
    uintptr_t vt = 0;
    unsigned char *cue;
    if (!id || !uirep_fn.find || !read_local(X4B(pnat_base, UIREP_MAP), &map, 8)) {
        return NULL;
    }
    cue = (unsigned char *)uirep_fn.find(map, id, 0);
    return cue && read_local(cue, &vt, 8) && vt == (uintptr_t)(X4P(SCRIPT_RNG_CUE_VT)) ? cue : NULL;
}
/* The ID with its script module's name: 0 when the module cannot be read (never a guessed check). */
static uint32_t uimis_cue_check(const unsigned char *cue, uint64_t id) {
    uintptr_t definition = 0, module = 0;
    char name[96];
    if (!cue || !read_local(cue + UIMIS_CUE_DEFINITION, &definition, 8) || !definition ||
        !read_local((void *)(definition + UIMIS_DEFINITION_MODULE), &module, 8) || !module ||
        !npc_string_with(uimis_read, module + UIMIS_MODULE_NAME, name, sizeof(name))) {
        return 0;
    }
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; name[i]; i++) {
        h = (h ^ (unsigned char)name[i]) * 1099511628211ULL;
    }
    return (uint32_t)lockstep_mix(h ^ id) | 1u;
}
/* The reference: the ID's 8 bytes, then the check's 4; 0 when the ID names no readable cue. */
static int uimis_put_cue(unsigned char out[UIMIS_REF], uint64_t id) {
    uint32_t check = uimis_cue_check(uimis_cue(id), id);
    if (!check) {
        return 0;
    }
    for (unsigned i = 0; i < 8; i++) {
        out[i] = (unsigned char)(id >> (8 * i));
    }
    for (unsigned i = 0; i < 4; i++) {
        out[8 + i] = (unsigned char)(check >> (8 * i));
    }
    return 1;
}
/* 1 = this client names the same cue, 0 = gone here, -1 = another cue under that ID: stop. */
static int uimis_resolve(const unsigned char in[UIMIS_REF], uint64_t *id) {
    uint32_t check = 0;
    *id = 0;
    for (unsigned i = 0; i < 8; i++) {
        *id |= (uint64_t)in[i] << (8 * i);
    }
    for (unsigned i = 0; i < 4; i++) {
        check |= (uint32_t)in[8 + i] << (8 * i);
    }
    unsigned char *cue = uimis_cue(*id);
    if (!cue) {
        return 0;
    }
    return uimis_cue_check(cue, *id) == check ? 1 : -1;
}
