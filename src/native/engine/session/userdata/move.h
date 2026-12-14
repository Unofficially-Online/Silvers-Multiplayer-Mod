/* Userdata view part, kept C: X4's string record over a text (for X4's set) and the move of a document's keys
 * into the shadow (a C-heap key list grown by realloc). Included by session/userdata.h and (Rust build)
 * session/userdata/c_kept.h. */

static void udv_string(udv_string_t *s, const char *text) {
    const size_t n = strlen(text);
    memset(s, 0, sizeof(*s));
    s->size = n;
    if (n < 16) {
        memcpy(s->u.buf, text, n);
        s->cap = 15;
    } else {
        s->u.ptr = text;
        s->cap = n;
    }
}
/* Every key of a document into the shadow (the first one of a name wins: the shadow keeps document A's), then out of it. */
static int udv_move_document(unsigned char *doc) {
    char **keys = NULL;
    size_t nkeys = 0, cap = 0;
    unsigned char **items;
    size_t count = udv_children(doc, &items);
    char *value = malloc(UDV_VALUE);
    if (!value) {
        return 0;
    }
    for (size_t i = 0; i < count; i++) {
        unsigned char *child = NULL;
        const char *name = NULL;
        if (!read_local(items + i, &child, 8) || !udv_child(child, &name, value, UDV_VALUE)) {
            continue;
        }
        char key[UDV_KEY];
        if (strnlen(name, UDV_KEY) >= UDV_KEY) {
            continue;
        }
        snprintf(key, sizeof(key), "%s", name);
        if (udv_find(key) < 0) {
            udv_shadow_put(key, value);
        }
        if (nkeys == cap) {
            cap = cap ? cap * 2 : 32;
            char **grown = realloc(keys, cap * sizeof(*keys));
            if (!grown) {
                break;
            }
            keys = grown;
        }
        keys[nkeys++] = udv_dup(key, UDV_KEY);
    }
    free(value);
    for (size_t i = 0; i < nkeys; i++) {
        if (keys[i]) {
            udv_doc_remove(doc, keys[i]);
            InterlockedIncrement64(&udv_moved);
            free(keys[i]);
        }
    }
    free(keys);
    return 1;
}
