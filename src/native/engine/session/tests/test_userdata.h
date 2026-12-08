/* native_gate_userdata_view (session/userdata.h): the canonical start (both documents' keys into the UI shadow and out of
 * the documents), the UI's exports (writes local, reads shadow first), the join state's round trip (the joiner's documents
 * become the saver's: its own keys go), and on X4.exe the pins and the export table entries. Synthetic documents with
 * X4's layout and fake set/remove: this proves the code paths, not X4's own functions (those run live). */
#define TUDV_MAX 64u
typedef struct {
    unsigned char root[0x100];
    unsigned char *items[TUDV_MAX];
} tudv_doc_t;
static tudv_doc_t tudv_docs[2];
static unsigned char tudv_children[2][TUDV_MAX][0x40];
static udv_string_t tudv_values[2][TUDV_MAX];
static char tudv_names[2][TUDV_MAX][64], tudv_texts[2][TUDV_MAX][128];
static unsigned char tudv_profile[0x200];
static int tudv_which(void *doc) {
    return doc == tudv_profile + UDV_DOC_A ? 0 : doc == tudv_profile + UDV_DOC_B ? 1 : -1;
}
static uint64_t *tudv_count(int d) {
    return (uint64_t *)(tudv_docs[d].root + 0xd0 + 0x28);
}
static void tudv_reset(void) {
    memset(tudv_docs, 0, sizeof(tudv_docs));
    memset(tudv_children, 0, sizeof(tudv_children));
    memset(tudv_profile, 0, sizeof(tudv_profile));
    for (int d = 0; d < 2; d++) {
        unsigned char *doc = tudv_profile + (d ? UDV_DOC_B : UDV_DOC_A), *root = tudv_docs[d].root,
                      *vec = root + 0xd0;
        void *r = root;
        memcpy(doc + 0x28, &r, 8);
        unsigned char **items = tudv_docs[d].items;
        memcpy(vec, &items, 8);
        uint64_t cap = TUDV_MAX;
        memcpy(vec + 0x20, &cap, 8); /* a heap vector (capacity not 4) */
    }
    void *p = tudv_profile;
    memcpy(X4P(UDV_PROFILE), &p, 8);
}
/* X4's set: a new child at the end, or the named child's text replaced. */
static char tudv_set(void *doc, const char *key, const void *value) {
    const int d = tudv_which(doc);
    assert(d >= 0);
    const udv_string_t *s = value;
    const char *text = s->cap >= 16 ? s->u.ptr : s->u.buf;
    uint64_t n = *tudv_count(d);
    unsigned slot = (unsigned)n;
    for (unsigned i = 0; i < n; i++) {
        if (!strcmp(*(const char **)(tudv_docs[d].items[i] + 0x10), key)) {
            slot = i;
        }
    }
    assert(slot < TUDV_MAX);
    unsigned char *child = tudv_children[d][slot];
    snprintf(tudv_names[d][slot], 64, "%s", key);
    snprintf(tudv_texts[d][slot], 128, "%.*s", (int)s->size, text);
    const char *name = tudv_names[d][slot];
    memcpy(child + 0x10, &name, 8);
    udv_string(&tudv_values[d][slot], tudv_texts[d][slot]);
    void *v = &tudv_values[d][slot];
    memcpy(child + 0x18, &v, 8);
    tudv_docs[d].items[slot] = child;
    if (slot == n) {
        *tudv_count(d) = n + 1;
    }
    return 1;
}
/* X4's remove: the named child out, the others closed up (their storage moved with them). */
static void tudv_remove(void *doc, const char *key) {
    const int d = tudv_which(doc);
    assert(d >= 0);
    uint64_t n = *tudv_count(d);
    for (unsigned i = 0; i < n; i++) {
        if (!strcmp(*(const char **)(tudv_docs[d].items[i] + 0x10), key)) {
            for (unsigned j = i; j + 1 < n; j++) {
                memcpy(tudv_names[d][j], tudv_names[d][j + 1], 64);
                memcpy(tudv_texts[d][j], tudv_texts[d][j + 1], 128);
                const char *name = tudv_names[d][j];
                memcpy(tudv_children[d][j] + 0x10, &name, 8);
                udv_string(&tudv_values[d][j], tudv_texts[d][j]);
                void *v = &tudv_values[d][j];
                memcpy(tudv_children[d][j] + 0x18, &v, 8);
                tudv_docs[d].items[j] = tudv_children[d][j];
            }
            *tudv_count(d) = n - 1;
            return;
        }
    }
}
static void tudv_put(int d, const char *key, const char *value) {
    udv_string_t s;
    udv_string(&s, value);
    tudv_set(tudv_profile + (d ? UDV_DOC_B : UDV_DOC_A), key, &s);
}
static const char *tudv_get(int d, const char *key) {
    for (unsigned i = 0; i < *tudv_count(d); i++) {
        if (!strcmp(tudv_names[d][i], key)) {
            return tudv_texts[d][i];
        }
    }
    return NULL;
}
static const char *tudv_orig_get(const char *name) {
    const char *v = tudv_get(0, name);
    return v ? v : "";
}
static const char *tudv_orig_get_signed(const char *name) {
    const char *v = tudv_get(1, name);
    return v ? v : tudv_orig_get(name);
}
static int tudv_orig_set_calls;
static void tudv_orig_set(const char *name, const char *value) {
    (void)name;
    (void)value;
    ++tudv_orig_set_calls;
}
static void test_userdata(void) {
    tudv_reset();
    udv_doc_set = tudv_set;
    udv_doc_remove = tudv_remove;
    /* a profile's documents before the session: a menu's key, MD stats of an earlier game, a Timelines rating */
    tudv_put(0, "firsttimestartmenu", "false");
    tudv_put(0, "scenario_race_1_best_rating", "3");
    tudv_put(0, "chat_general", "1234567890123456789"); /* a value past the inline 15 bytes */
    tudv_put(1, "known_lockbox_rare", "4");
    tudv_put(1, "firsttimestartmenu", "true");
    assert(*tudv_count(0) == 3 && *tudv_count(1) == 2);
    udv_shadow_clear();
    udv_moved = 0;
    udv_move_document(udv_document(UDV_DOC_A));
    udv_move_document(udv_document(UDV_DOC_B));
    /* the canonical start: nothing left in X4's documents; the UI keeps every value, document A's first */
    assert(*tudv_count(0) == 0 && *tudv_count(1) == 0 && udv_moved == 5 && udv_count == 4);
    assert(!strcmp(udv_shadow_get("firsttimestartmenu"), "false") &&
           !strcmp(udv_shadow_get("chat_general"), "1234567890123456789"));
    assert(!strcmp(udv_shadow_get("scenario_race_1_best_rating"), "3") &&
           !strcmp(udv_shadow_get("known_lockbox_rare"), "4"));
    /* the UI's exports: a write stays in the shadow, a read sees the shadow, then X4's documents */
    udv_get_orig = tudv_orig_get;
    udv_get_signed_orig = tudv_orig_get_signed;
    udv_set_orig = tudv_orig_set;
    udv_armed = 1;
    tudv_orig_set_calls = 0;
    udv_ui_writes = udv_sim_writes = 0;
    udv_last_sim[0] = 0;
    udv_set_user_data("chat_group_7", "42");
    assert(udv_ui_writes == 1 && tudv_orig_set_calls == 0 && *tudv_count(0) == 0 &&
           !strcmp(udv_get_user_data("chat_group_7"), "42"));
    tudv_put(0, "story_hq_signal_leak", "1"); /* MD's write in the session: X4's own */
    assert(!strcmp(udv_get_user_data("story_hq_signal_leak"), "1") &&
           !strcmp(udv_get_user_data("nothing"), ""));
    tudv_put(1, "timelines_scenarios_finished", "2");
    assert(!strcmp(udv_get_user_data_signed("timelines_scenarios_finished"), "2"));
    udv_set_user_data("tutorial_started_from", "1"); /* a key some MD reads: counted, still local */
    assert(udv_sim_writes == 1 && !strcmp(udv_last_sim, "tutorial_started_from") &&
           !tudv_get(0, "tutorial_started_from"));
    udv_set_user_data(NULL, "x");
    assert(tudv_orig_set_calls == 1); /* X4's own answer to a bad call */
    /* the join state: the saver's documents; the joiner's become exactly those */
    tudv_put(0, "limited_blueprint_ship_arg_s_racer_01_a", "1");
    tudv_put(0, "empty", "");
    char state[4096];
    int n = udv_state(state, sizeof(state));
    assert(n > 0 && !strncmp(state, "v1|a:", 5) && strstr(state, "|b:"));
    char saved_a[3][128], saved_b[128];
    for (unsigned i = 0; i < 3; i++) {
        snprintf(saved_a[i], 128, "%s=%s", tudv_names[0][i], tudv_texts[0][i]);
    }
    snprintf(saved_b, 128, "%s=%s", tudv_names[1][0], tudv_texts[1][0]);
    tudv_reset();
    tudv_put(0, "story_hq_signal_leak", "0");
    tudv_put(0, "joiner_only", "9");
    tudv_put(1, "also_joiner", "1");
    tudv_put(1, "x", "y");
    assert(udv_restore_state(state));
    assert(*tudv_count(0) == 3 && *tudv_count(1) == 1);
    assert(!strcmp(tudv_get(0, "story_hq_signal_leak"), "1") &&
           !strcmp(tudv_get(0, "limited_blueprint_ship_arg_s_racer_01_a"), "1") &&
           !strcmp(tudv_get(0, "empty"), "") && !tudv_get(0, "joiner_only"));
    assert(!strcmp(tudv_get(1, "timelines_scenarios_finished"), "2") && !tudv_get(1, "also_joiner") &&
           !tudv_get(1, "x"));
    char again[4096];
    assert(udv_state(again, sizeof(again)) == n && !strcmp(again, state));
    assert(!udv_restore_state("v1|a:zz=01|b:") && !udv_restore_state("v2|a:|b:") &&
           !udv_restore_state("v1|a:6162"));
    udv_armed = 0;
    udv_shadow_clear();
    udv_doc_set = NULL;
    udv_doc_remove = NULL;
    memset(X4P(UDV_PROFILE), 0, 8);
    printf("userdata view: the canonical start, the UI's writes local and reads shadow first, the join state's round trip PASS\n");
}
static unsigned char *test_pmath_map(const char *path); /* determinism/float/tests/test_portable_math.h */
static void test_userdata_native_image(const char *path) {
    unsigned char *prior = image;
    image = test_pmath_map(path);
    {
        FILE *file = fopen(path, "rb");
        assert(file); /* the mapping holds the sections only: the headers with the export table's directory */
        assert(fread(image, 1, 0x400, file) == 0x400);
        fclose(file);
    }
    assert(udv_pins());
    assert(udv_find_entries(image, 0x6fa9000u));
    for (unsigned i = 0; i < UDV_EXPORTS; i++) {
        assert(udv_entries[i] && image + *udv_entries[i] == X4P(udv_rvas[i]));
    }
    /* the lookup reads the profile's documents at +0x178 (GetUserData) and +0x1a8 with +0x178 (GetUserDataSigned) */
    {
        const unsigned char *at = X4P(UDV_EXPORT_GET) + 0x47;
        int32_t rel = 0;
        memcpy(&rel, at + 3, 4);
        assert(at[0] == 0x48 && at[1] == 0x8b && at[2] == 0x05 &&
               X4REL(UDV_EXPORT_GET + 0x47u + 7u, rel) == UDV_PROFILE);
        assert(!memcmp(X4P(UDV_EXPORT_GET) + 0x53, "\x48\x05\x78\x01\x00\x00", 6));
    }
    for (unsigned i = 0; i < UDV_EXPORTS; i++) {
        udv_entries[i] = NULL;
    }
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    printf("userdata view native image: pins, the three export entries at the build's RVAs, the profile documents PASS\n");
}
