/* X4's playing voices, read only (diagnostics/census/sound_census.h): the walk of a synthetic manager's two-level tree, the
 * voice's words, the loudest kept, the answer's text; the pins of this build. */
static float scen_test_gains[8];
static unsigned scen_test_errors;
static void scen_test_getf(unsigned source, unsigned param, float *value) {
    assert(param == SCEN_AL_GAIN);
    *value = source < 8 ? scen_test_gains[source] : -2.0f;
}
static unsigned scen_test_error(void) {
    scen_test_errors++;
    return 0;
}
/* AL_POSITION: source 1 at (300, 400, 0), 500 m from the listener; every other source at the origin. */
static void scen_test_getfv(unsigned source, unsigned param, float *value) {
    assert(param == SCEN_AL_POSITION);
    value[0] = source == 1 ? 300.0f : 0.0f;
    value[1] = source == 1 ? 400.0f : 0.0f;
    value[2] = 0.0f;
}
/* A node of the layout: parent, left, right, the value at +0x20 (a definition or a voice), a nested header at +0x30. */
static unsigned char *scen_test_node(unsigned char *at, unsigned char *parent, unsigned char *left,
                                     unsigned char *right, void *value) {
    memset(at, 0, 0x60);
    memcpy(at, &parent, 8);
    memcpy(at + 8, &left, 8);
    memcpy(at + 0x10, &right, 8);
    memcpy(at + 0x20, &value, 8);
    return at;
}
static void scen_test_voice(unsigned char *v, const void *vtable, unsigned state, unsigned source,
                            const unsigned char *def, unsigned char *emitter, float att) {
    memset(v, 0, 0x198);
    memcpy(v, &vtable, 8);
    v[0x60] = 1;
    memcpy(v + 0x128, &state, 4);
    memcpy(v + 0x194, &source, 4);
    memcpy(v + 0xe0, &def, 8);
    memcpy(v + 0x80, &emitter, 8);
    memcpy(v + 0x130, &att, 4);
    const float one = 1.0f;
    memcpy(v + 0x190, &one, 4);
    memcpy(v + 0x12c, &one, 4);
    const uint32_t flags = 0x20;
    memcpy(v + 0xe8, &flags, 4);
}
static void test_sound_census(void) {
    static unsigned char manager[0x200], outer[3][0x60], inner[5][0x60], voices[5][0x198], defs[2][0x100],
            component[0x80], longname[64];
    static const unsigned char vtable[8] = {0};
    static float curve[8] = {0.0f, 1.0f, 0.1f, 0.5f, 0.5f, 0.1f, 1.0f, 0.0f}; /* (x of the range, gain) */
    scen_voice out[SCEN_MAX];
    unsigned walked, playing, bad;
    /* X4's distance curve: linear between its points (x times the range), its default without four points */
    assert(scen_curve(curve, 4, 2000.0f, 0.0f) == 1.0f && scen_curve(curve, 4, 2000.0f, 200.0f) == 0.5f &&
           fabsf(scen_curve(curve, 4, 2000.0f, 500.0f) - 0.35f) < 1e-6f);
    assert(scen_curve(curve, 4, 2000.0f, 2000.0f) == 0.0f && scen_curve(curve, 4, 2000.0f, 5000.0f) == 0.0f);
    assert(fabsf(scen_curve(NULL, 0, 1000.0f, 100.0f) - 0.2f) < 1e-6f &&
           fabsf(scen_curve(curve, 3, 1000.0f, 175.0f) - 0.125f) < 1e-6f);
    /* two definitions: a short name inline, a long one on the heap (capacity > 15); the first a range of 2 km and the curve */
    memset(defs, 0, sizeof(defs));
    memcpy(defs[0] + 8, "wpn_laser", 9);
    const uint64_t s0 = 9, c0 = 15;
    memcpy(defs[0] + 0x18, &s0, 8);
    memcpy(defs[0] + 0x20, &c0, 8);
    const float range = 2.0f;
    memcpy(defs[0] + 0xdc, &range, 4);
    float *cb = curve, *ce = curve + 8;
    memcpy(defs[0] + 0xe0, &cb, 8);
    memcpy(defs[0] + 0xe8, &ce, 8);
    memset(longname, 0, sizeof(longname));
    memcpy(longname, "explosion_big ship_m 01", 23);
    unsigned char *lp = longname;
    const uint64_t s1 = 23, c1 = 31;
    memcpy(defs[1] + 8, &lp, 8);
    memcpy(defs[1] + 0x18, &s1, 8);
    memcpy(defs[1] + 0x20, &c1, 8);
    /* an emitter: a component whose +0x30 is the interface, its runtime ID at +8 */
    memset(component, 0, sizeof(component));
    const uint64_t id = 0x3d7b2;
    memcpy(component + 8, &id, 8);
    /* outer tree: root outer[1] with left outer[0]; header = manager+0x90, leftmost outer[0] */
    unsigned char *header = manager + SCEN_TREE;
    memset(manager, 0, sizeof(manager));
    scen_test_node(outer[1], header, outer[0], NULL, defs[1]);
    scen_test_node(outer[0], outer[1], NULL, NULL, defs[0]);
    unsigned char *root = outer[1], *leftmost = outer[0];
    memcpy(header + 8, &root, 8);
    memcpy(header + 0x20, &leftmost, 8);
    /* outer[0] (wpn_laser): three voices, root inner[1] with left inner[0] and right inner[2] */
    unsigned char *h0 = outer[0] + 0x30;
    scen_test_node(inner[1], h0, inner[0], inner[2], voices[1]);
    scen_test_node(inner[0], inner[1], NULL, NULL, voices[0]);
    scen_test_node(inner[2], inner[1], NULL, NULL, voices[2]);
    unsigned char *r0 = inner[1], *l0 = inner[0];
    memcpy(h0 + 8, &r0, 8);
    memcpy(h0 + 0x20, &l0, 8);
    /* outer[1] (the explosion): a playing voice and one that is no voice (another vtable) */
    unsigned char *h1 = outer[1] + 0x30;
    scen_test_node(inner[3], h1, NULL, inner[4], voices[3]);
    scen_test_node(inner[4], inner[3], NULL, NULL, voices[4]);
    unsigned char *r1 = inner[3];
    memcpy(h1 + 8, &r1, 8);
    memcpy(h1 + 0x20, &r1, 8);
    scen_test_voice(voices[0], vtable, 7, 1, defs[0], component + 0x30, 0.5f);
    scen_test_voice(voices[1], vtable, 1, 2, defs[0], NULL, 0.9f); /* not playing: counted, not listed */
    scen_test_voice(voices[2], vtable, 9, 3, defs[0], NULL, 0.25f);
    scen_test_voice(voices[3], vtable, 8, 4, defs[1], component + 0x30, 1.0f);
    scen_test_voice(voices[4], (const void *)(vtable + 1), 8, 5, defs[1], NULL, 1.0f);
    const uint32_t positional = 1;
    memcpy(voices[0] + 0x64, &positional, 4); /* OpenAL places this one: its curve applies */
    scen_test_gains[1] = 0.40f;
    scen_test_gains[2] = 0.9f;
    scen_test_gains[3] = 0.05f;
    scen_test_gains[4] = 0.75f;
    scen_get_f prior_getf = scen_al_getf, prior_getfv = scen_al_getfv;
    scen_error_f prior_error = scen_al_error;
    scen_al_getf = scen_test_getf;
    scen_al_getfv = scen_test_getfv;
    scen_al_error = scen_test_error;
    scen_test_errors = 0;
    unsigned kept = scen_walk(manager, vtable, out, SCEN_MAX, &walked, &playing, &bad);
    assert(kept == 3 && walked == 4 && playing == 3 && bad == 1);
    assert(scen_test_errors == 8); /* an alGetError after every query (gain and position) */
    /* the loudest first, by the effective gain: the positional voice's gain 0.40 at 500 m of its 2 km curve, 0.35 of it */
    assert(!strcmp(out[0].name, "explosion_big_ship_m_01") && out[0].gain == 0.75f && out[0].eff == 0.75f &&
           out[0].pos == 0.0f && out[0].emitter == 0x3d7b2 && out[0].state == 8);
    assert(!strcmp(out[1].name, "wpn_laser") && out[1].gain == 0.40f && fabsf(out[1].eff - 0.14f) < 1e-6f &&
           out[1].pos == 500.0f && out[1].att == 0.5f && out[1].emitter == 0x3d7b2 && out[1].dim == 3);
    assert(!strcmp(out[2].name, "wpn_laser") && out[2].gain == 0.05f && out[2].eff == 0.05f &&
           !out[2].emitter);
    /* a cap of 2 keeps the two loudest */
    kept = scen_walk(manager, vtable, out, 2, &walked, &playing, &bad);
    assert(kept == 2 && playing == 3 && out[0].gain == 0.75f && out[1].gain == 0.40f);
    /* Equal gain retains the earlier voice in a full list and preserves order when both fit. */
    const float saved_gain = scen_test_gains[4];
    scen_test_gains[4] = scen_test_gains[3];
    kept = scen_walk(manager, vtable, out, 2, &walked, &playing, &bad);
    assert(kept == 2 && playing == 3 && out[1].state == 9 && out[1].gain == scen_test_gains[3]);
    kept = scen_walk(manager, vtable, out, SCEN_MAX, &walked, &playing, &bad);
    assert(kept == 3 && out[1].state == 9 && out[2].state == 8 && out[1].eff == out[2].eff);
    scen_test_gains[4] = saved_gain;
    /* the effective gain decides: the positional voice quieter than the 0.05 one when it is far */
    scen_test_gains[1] = 0.10f;
    kept = scen_walk(manager, vtable, out, SCEN_MAX, &walked, &playing, &bad);
    assert(kept == 3 && out[1].gain == 0.05f && fabsf(out[2].eff - 0.035f) < 1e-6f);
    scen_test_gains[1] = 0.40f;
    /* without alGetSourcefv: no position, the gain as it is */
    scen_al_getfv = NULL;
    kept = scen_walk(manager, vtable, out, SCEN_MAX, &walked, &playing, &bad);
    assert(kept == 3 && out[1].pos == -1.0f && out[1].eff == 0.40f);
    scen_al_getfv = scen_test_getfv;
    /* the answer */
    char text[4096];
    const uint32_t counts[2] = {3, 250};
    float cls[21];
    for (unsigned i = 0; i < 21; i++) {
        cls[i] = i == 3 ? 0.0f : 1.0f;
    }
    kept = scen_walk(manager, vtable, out, SCEN_MAX, &walked, &playing, &bad);
    int n = scen_format(out, kept, walked, playing, bad, counts, cls, text, sizeof(text));
    static const char head[] = "n=4 play=3 s2=3 s3=250 bad=1 cls=1,1,1,0,1,";
    assert(n > 0 && !strncmp(text, head, sizeof(head) - 1));
    assert(strstr(
            text,
            " v=explosion_big_ship_m_01:3:0:20:3d7b2:0.7500:1.000:1.000:1.000:0.000:0:0:0.7500;wpn_laser:3:1:20:3d7b2:0.4000:0.500:"));
    assert(strstr(text, ":500:0.1400;wpn_laser:3:0:20:0:0.0500:"));
    /* a buffer too small for every entry keeps the loudest that fit; one too small for the head refuses */
    const int whole = n;
    n = scen_format(out, kept, walked, playing, bad, counts, cls, text, (size_t)whole - 20);
    assert(n > 0 && n < whole && !strstr(text, ";wpn_laser:3:0:20:0:0.0500"));
    assert(!scen_format(out, kept, walked, playing, bad, counts, cls, text, 20));
    /* an empty tree: the header is its own leftmost */
    unsigned char *self = header;
    memcpy(header + 0x20, &self, 8);
    assert(!scen_walk(manager, vtable, out, SCEN_MAX, &walked, &playing, &bad) && !walked && !bad);
    /* a node whose words cannot be read counts as bad and ends the walk */
    unsigned char *wild = (unsigned char *)(uintptr_t)0x10;
    memcpy(header + 0x20, &wild, 8);
    assert(!scen_walk(manager, vtable, out, SCEN_MAX, &walked, &playing, &bad) && bad >= 1);
    scen_al_getf = prior_getf;
    scen_al_getfv = prior_getfv;
    scen_al_error = prior_error;
    assert(!scen_pins_ok(NULL) && !scen_find_getfv(NULL));
}
/* Reject either missing import without publishing part of a new callback pair. */
static void scen_test_missing_import(unsigned char *slot) {
    uint64_t prior;
    memcpy(&prior, slot, sizeof(prior));
    assert(prior);
    scen_al_getf = scen_test_getf;
    scen_al_error = scen_test_error;
    const scen_get_f vector = scen_al_getfv;
    memset(slot, 0, sizeof(prior));
    assert(!scen_pins_ok(image));
    assert(scen_al_getf == scen_test_getf && scen_al_error == scen_test_error && scen_al_getfv == vector);
    memcpy(slot, &prior, sizeof(prior));
    assert(scen_pins_ok(image));
}
static void test_sound_census_native_image(const char *path) {
    unsigned char *prior = image;
    scen_get_f prior_getf = scen_al_getf;
    scen_error_f prior_error = scen_al_error;
    image = test_pmath_map(path);
    assert(scen_pins_ok(image));
    /* in the file's mapping the two import slots still name their functions (hint, then the name) */
    uint64_t getf = 0, error = 0;
    memcpy(&getf, X4P(SCEN_IAT_GETSOURCEF), 8);
    memcpy(&error, X4P(SCEN_IAT_GETERROR), 8);
    assert(getf && error && !strcmp((const char *)X4P(getf) + 2, "alGetSourcef") &&
           !strcmp((const char *)X4P(error) + 2, "alGetError"));
    scen_test_missing_import(X4P(SCEN_IAT_GETSOURCEF));
    scen_test_missing_import(X4P(SCEN_IAT_GETERROR));
    /* the vtable the census checks voices by is the one the voice's constructor stores (0x14eee63: lea rax,[0x2caf988]) */
    int32_t rel;
    memcpy(&rel, X4P(0x14eee66u), 4);
    assert(X4P(0x14eee63u)[0] == 0x48 && X4P(0x14eee64u)[0] == 0x8d &&
           X4REL(0x14eee6au, rel) == SCEN_VOICE_VTABLE);
    for (unsigned i = 0; i < sizeof(scen_pins) / sizeof(*scen_pins); i++) {
        X4P(scen_pins[i].rva + 7)[0] ^= 1;
        assert(!scen_pins_ok(image));
        X4P(scen_pins[i].rva + 7)[0] ^= 1;
    }
    assert(scen_pins_ok(image));
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    scen_al_getf = prior_getf;
    scen_al_error = prior_error;
}
