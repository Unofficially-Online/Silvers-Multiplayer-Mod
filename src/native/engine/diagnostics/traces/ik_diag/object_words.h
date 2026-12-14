/* IK diag part: an object's words with portable keys (gate.object_words). Included by
 * diagnostics/traces/ik_diag.h. */

/* ---- Object words (gate.object_words) ---- */

#define OWATCH_TEXT 2048u
#define OWATCH_VIA 4u
/* One word as two clients' rows compare it: "k<key>" for a component with a portable key, "p" for another
 * readable address (other on every client), else its value in hex. */
static int owatch_word(uint64_t word, char *out, size_t capacity) {
    uint64_t id = 0, probe = 0;
    unsigned klass = WORLD_KEY_NONE;
    if (word >= 0x10000u && word < 0x800000000000ull && join_read((const void *)(uintptr_t)word, &probe, 8)) {
        const uint64_t key = join_read((const void *)(uintptr_t)(word + 8), &id, 8) && id
                                     ? world_identity_key(id, &klass)
                                     : 0;
        return key ? snprintf(out, capacity, "k%016llx", (unsigned long long)key)
                   : snprintf(out, capacity, "p");
    }
    return snprintf(out, capacity, "%llx", (unsigned long long)word);
}
/* The via text: up to OWATCH_VIA hex offsets (each <= 0x10000) separated by commas; -1 on anything else. */
static int owatch_via(const char *text, unsigned via[OWATCH_VIA]) {
    unsigned n = 0;
    if (!text || !*text) {
        return 0;
    }
    for (const char *at = text;;) {
        unsigned value = 0, digits = 0;
        for (;; at++) {
            const char c = *at;
            const int d = c >= '0' && c <= '9'   ? c - '0'
                          : c >= 'a' && c <= 'f' ? c - 'a' + 10
                          : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                 : -1;
            if (d < 0) {
                break;
            }
            value = value * 16u + (unsigned)d;
            if (++digits > 5 || value > 0x10000u) {
                return -1;
            }
        }
        if (!digits || n >= OWATCH_VIA) {
            return -1;
        }
        via[n++] = value;
        if (!*at) {
            return (int)n;
        }
        if (*at != ',') {
            return -1;
        }
        at++;
    }
}
/* count words from object+offset, after following the via pointers; raw writes every word in hex. */
static int owatch_words(unsigned char *object, unsigned offset, unsigned count, const unsigned *via,
                        unsigned vias, int raw, char *out, size_t capacity) {
    unsigned char *base = object;
    size_t used = 0;
    if (!object || !count || count > 64u || offset > 0x10000u || vias > OWATCH_VIA || capacity < 2) {
        return 0;
    }
    for (unsigned i = 0; i < vias; i++) {
        if (via[i] > 0x10000u || !join_read(base + via[i], &base, 8) || !base) {
            return 0;
        }
    }
    out[0] = 0;
    for (unsigned i = 0; i < count; i++) {
        uint64_t word = 0;
        char one[24];
        if (!join_read(base + offset + 8u * i, &word, 8)) {
            snprintf(one, sizeof(one), "?");
        } else if ((raw ? snprintf(one, sizeof(one), "%llx", (unsigned long long)word)
                        : owatch_word(word, one, sizeof(one))) <= 0) {
            return 0;
        }
        const int n = snprintf(out + used, capacity - used, "%s%s", i ? "," : "", one);
        if (n < 0 || (size_t)n >= capacity - used) {
            return 0;
        }
        used += (size_t)n;
    }
    return 1;
}
/* gate.object_words(runtime, offset, count[, via]): 1..64 words. via names up to four pointers to follow
 * first ("6b0,8,0"); a leading 'r' writes every word in hex. nil without the object or on a bad pointer. */
static int lua_object_words(lua_State *L) {
    const double runtime = p_lua_tonumber(L, 1), offset = p_lua_tonumber(L, 2), count = p_lua_tonumber(L, 3);
    const char *via_text = p_lua_tolstring(L, 4, NULL);
    unsigned via[OWATCH_VIA];
    char out[OWATCH_TEXT];
    const int raw = via_text && via_text[0] == 'r', vias = owatch_via(raw ? via_text + 1 : via_text, via);
    if (!accept_ui() || !isfinite(runtime) || runtime < 1 || runtime > 2199023255551.0 ||
        floor(runtime) != runtime || !isfinite(offset) || offset < 0 || !isfinite(count) || count < 1 ||
        vias < 0) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned char *object = join_object((uint64_t)runtime);
    if (!object || !owatch_words(object, (unsigned)offset, (unsigned)count, via, (unsigned)vias, raw, out,
                                 sizeof(out))) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, strlen(out));
    return 1;
}
