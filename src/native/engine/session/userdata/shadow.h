/* Userdata view part, kept C: the UI's shadow of keys and values, strings of the C heap (malloc, copy, free)
 * that tests read by pointer. Included by session/userdata.h and (Rust build) session/userdata/c_kept.h. */

static udv_entry_t udv_shadow[UDV_SHADOW];
static unsigned udv_count;
static int udv_find(const char *key) {
    for (unsigned i = 0; i < udv_count; i++) {
        if (!strcmp(udv_shadow[i].key, key)) {
            return (int)i;
        }
    }
    return -1;
}
static const char *udv_shadow_get(const char *key) {
    if (!key) {
        return NULL;
    }
    const int i = udv_find(key);
    return i < 0 ? NULL : udv_shadow[i].value;
}
static char *udv_dup(const char *text, size_t cap) {
    size_t n = strnlen(text, cap);
    char *out = malloc(n + 1);
    if (out) {
        memcpy(out, text, n);
        out[n] = 0;
    }
    return out;
}
/* 1 kept, 0 refused (too long, full, no memory). A key already there gets the new value. */
static int udv_shadow_put(const char *key, const char *value) {
    if (!key || !value || !key[0] || strnlen(key, UDV_KEY) >= UDV_KEY ||
        strnlen(value, UDV_VALUE) >= UDV_VALUE) {
        return 0;
    }
    char *v = udv_dup(value, UDV_VALUE);
    if (!v) {
        return 0;
    }
    const int i = udv_find(key);
    if (i >= 0) {
        free(udv_shadow[i].value);
        udv_shadow[i].value = v;
        return 1;
    }
    if (udv_count >= UDV_SHADOW) {
        free(v);
        InterlockedIncrement64(&udv_full);
        return 0;
    }
    char *k = udv_dup(key, UDV_KEY);
    if (!k) {
        free(v);
        return 0;
    }
    udv_shadow[udv_count].key = k;
    udv_shadow[udv_count].value = v;
    ++udv_count;
    return 1;
}
static void udv_shadow_clear(void) {
    for (unsigned i = 0; i < udv_count; i++) {
        free(udv_shadow[i].key);
        free(udv_shadow[i].value);
    }
    udv_count = 0;
}
