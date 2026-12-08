/* Sound census: the voices X4 plays on this client right now, loudest first, with the gain each one gets.
 * Two clients at one spot should hear the same; the difference is what each client's own listener hears.
 * Use it through the render test's rp_sound rows or native_gate_sound_watch's warning counts.
 * Turn on: no switch. gate.sound_census(max) answers on the UI thread when this build's pins hold.
 * Limits: read only, nothing installed, no X4 code called. OpenAL is asked through X4's imports. max 1..64.
 * History: docs/native/history/sound_census.md */

/* How it works.
 * X4's sound manager keeps every voice in a tree by its sound definition, and a second tree per definition.
 * The census walks both trees as X4's own update loop does and reads each voice as the last sound update left
 * it. OpenAL's gain of the voice's source is asked through X4's own import. A voice that OpenAL places by
 * distance also gets its effective gain: the gain times X4's distance curve at the source's distance from the
 * listener. */

/* Entry points.
 *   lua_sound_census(L)    gate.sound_census(max), registered in core/gate.c: the render test's op
 *                          rp_sound (native_gate_ui_replay_core.lua) and native_gate_probe.lua
 *                          X4LAN_SOUND_WATCH, every 6 frames; UI thread
 *   scen_walk, scen_voice_read, scen_format, scen_curve   internal; also the module's test */

/* Switches and status: none of its own; native_gate_sound_watch (diagnostic, off) is one of its callers.
 * The answer: "n=<voices> play=<playing> s2=<2D> s3=<3D> bad=<unreadable> cls=<7 x 3 class factors>
 * v=<entries>", an entry per playing voice, loudest first, at most max. It is nil off the UI thread, with max
 * out of 1..64, or when this build's pins do not hold. */

/* ---- X4's sound manager, voices and OpenAL imports ---- */

#define SCEN_MANAGER 0x6cf15b8u
#define SCEN_TREE 0x90u                 /* the voices by definition */
#define SCEN_COUNTS 0x138u              /* the playing 2D voices; +4 the 3D ones */
#define SCEN_VOICE_VTABLE 0x2caf988u    /* XSfx::SoundInstance */
#define SCEN_CLASS_A 0x2f4bbc8u         /* the class volumes (7 floats each) */
#define SCEN_CLASS_B 0x2f4bba8u
#define SCEN_CLASS_C 0x29dfe90u
#define SCEN_IAT_GETSOURCEF 0x1bc1790u  /* X4's imports of OpenAL32.dll */
#define SCEN_IAT_GETERROR 0x1bc17a0u
#define SCEN_AL_GAIN 0x100au
#define SCEN_AL_POSITION 0x1004u
#define SCEN_CURVE_MAX 8u    /* points of a distance curve read */
#define SCEN_MAX 64u         /* voices in one answer */
#define SCEN_WALK_MAX 4096u  /* tree nodes visited at most */
#define SCEN_NAME 40u        /* bytes of a definition's name */
static const struct {
    unsigned rva, size;
    const char *sha;
} scen_pins[] = {
        {0x14f1af0u, 902u,
         "ebb11cdc1d49e321f18f99c055a6c5e06c46095af069df1ce9f9312eb74ebad5"},   /* the gain's factors */
        {0x14f1740u, 793u,
         "6698aed37d34e78bed14987ee22b534e210a3509da4894349c5d3b1c9762809f"}, /* the distance attenuation */
        {0x14f1120u, 977u,
         "75faed7727102adae99fddbff055fa74cd86387549bcbde9db7072015dfdee4c"}, /* the placement and occlusion */
        {0x14f4730u, 210u,
         "1ed809811f1d83bae061638a28caaf442f25d5598bbfaa01fb9dba5c4344c25d"}, /* AL_GAIN set */
        {0x14f6700u, 703u,
         "fabbdee3f70f2fc975b9a1be68ace8237809e8bc7ed3bcba3b9d6135134cc125"}, /* the update's walk of the tree */
        {0x14f1500u, 568u,
         "80dba5135c4850c42fd6a757a1d1a99890fb4dbaa199bd48c27cc4368296da05"}}; /* the voice's update */
/* One voice as the answer shows it. */
typedef struct {
    uint64_t emitter; /* the emitter component's runtime ID, 0 none */
    float gain, att, vol, var, fade, pos, eff;
    uint32_t flags, state, mode;
    unsigned char dim, filter;
    char name[SCEN_NAME];
} scen_voice;

/* ---- State (UI thread, set at the first call) ---- */

typedef void (*scen_get_f)(unsigned, unsigned, float *);
typedef unsigned (*scen_error_f)(void);
static scen_get_f scen_al_getf; /* X4's alGetSourcef (tests: their own) */
static scen_get_f scen_al_getfv; /* alGetSourcefv of the same OpenAL module; NULL: no positions */
static scen_error_f scen_al_error;
static int scen_pinned = -1; /* -1 not checked yet, 0 refused, 1 this build */

/* ---- Pins and OpenAL ---- */

/* 1 when the update's functions hash as pinned; then X4's imports of OpenAL are kept. */
static int scen_pins_ok(const unsigned char *base) {
    if (!base) {
        return 0;
    }
    for (unsigned i = 0; i < sizeof(scen_pins) / sizeof(*scen_pins); i++) {
        if (!hash_ok(X4B(base, scen_pins[i].rva), scen_pins[i].size, scen_pins[i].sha)) {
            return 0;
        }
    }
    void *getf = NULL, *error = NULL;
    if (!read_local(X4B(base, SCEN_IAT_GETSOURCEF), &getf, 8) ||
        !read_local(X4B(base, SCEN_IAT_GETERROR), &error, 8) || !getf || !error) {
        return 0;
    }
    scen_al_getf = (scen_get_f)getf;
    scen_al_error = (scen_error_f)error;
    return 1;
}
/* alGetSourcefv beside the alGetSourcef X4 imports (the module that holds it); NULL when there is none. */
static scen_get_f scen_find_getfv(void *getf) {
    HMODULE module = NULL;
    if (!getf ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)getf, &module) ||
        !module) {
        return NULL;
    }
    return (scen_get_f)(void *)GetProcAddress(module, "alGetSourcefv");
}

/* ---- The distance curve ---- */

/* X4's distance curve of an OpenAL-placed voice at `metres`: BE_Setup3D's points, x times the range in
 * metres, or its default without four points. Linear between points, the last point's gain beyond it. */
static float scen_curve(const float *points, unsigned count, float range_m, float metres) {
    static const float fallback[8] = {0.0f, 1.0f, 0.1f, 0.2f, 0.25f, 0.05f, 1.0f, 0.0f};
    if (count != 4u) {
        points = fallback;
        count = 4u;
    }
    if (metres <= points[0] * range_m) {
        return points[1];
    }
    for (unsigned i = 1; i < count; i++) {
        const float x0 = points[2u * i - 2u] * range_m, x1 = points[2u * i] * range_m;
        if (metres < x1) {
            return x1 > x0 ? points[2u * i - 1u] +
                                     (points[2u * i + 1u] - points[2u * i - 1u]) * (metres - x0) / (x1 - x0)
                           : points[2u * i + 1u];
        }
    }
    return points[2u * count - 1u];
}

/* ---- The trees ---- */

/* The next node of a tree in order, the header at the end; NULL when a word cannot be read. */
static unsigned char *scen_next(unsigned char *node, unsigned char *header) {
    unsigned char *right = NULL, *left = NULL, *parent = NULL, *child = NULL;
    if (!read_local(node + 0x10, &right, 8)) {
        return NULL;
    }
    if (right) {
        for (unsigned depth = 0; depth < 64; depth++) {
            if (!read_local(right + 8, &left, 8)) {
                return NULL;
            }
            if (!left) {
                return right;
            }
            right = left;
        }
        return NULL;
    }
    for (unsigned depth = 0; depth < 64; depth++) {
        if (!read_local(node, &parent, 8) || !parent) {
            return NULL;
        }
        if (parent == header) {
            return header;
        }
        if (!read_local(parent + 8, &child, 8)) {
            return NULL;
        }
        if (child == node) {
            return parent;
        }
        node = parent;
    }
    return NULL;
}

/* ---- A voice ---- */

/* A definition's name, other characters as '_'; "-" when it has none. */
static void scen_name(const unsigned char *def, char *out) {
    uint64_t size = 0, capacity = 0;
    unsigned char *text = NULL;
    char raw[SCEN_NAME];
    out[0] = '-';
    out[1] = 0;
    if (!def || !read_local(def + 0x18, &size, 8) || !read_local(def + 0x20, &capacity, 8) || !size) {
        return;
    }
    const unsigned char *at = def + 8;
    if (capacity > 15) {
        if (!read_local(def + 8, &text, 8) || !text) {
            return;
        }
        at = text;
    }
    const size_t n = size < SCEN_NAME - 1u ? (size_t)size : SCEN_NAME - 1u;
    if (!read_local(at, raw, n)) {
        return;
    }
    for (size_t i = 0; i < n; i++) {
        const char c = raw[i];
        out[i] = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ? c
                                                                                                        : '_';
    }
    out[n] = 0;
}
/* One voice into v; 0 when it is not a voice (its vtable) or a word cannot be read. */
static int scen_voice_read(const unsigned char *voice, const unsigned char *vtable, scen_voice *v) {
    unsigned char raw[0x198];
    unsigned char *emitter = NULL, *filter = NULL, *def = NULL;
    void *vt = NULL;
    memset(v, 0, sizeof(*v));
    if (!voice || !read_local(voice, raw, sizeof(raw))) {
        return 0;
    }
    memcpy(&vt, raw, 8);
    if (vt != (const void *)vtable) {
        return 0;
    }
    v->dim = raw[0x60] ? 3 : 2;
    memcpy(&v->mode, raw + 0x64, 4);
    memcpy(&filter, raw + 0x70, 8);
    memcpy(&emitter, raw + 0x80, 8);
    memcpy(&def, raw + 0xe0, 8);
    memcpy(&v->flags, raw + 0xe8, 4);
    memcpy(&v->state, raw + 0x128, 4);
    memcpy(&v->var, raw + 0x12c, 4);
    memcpy(&v->att, raw + 0x130, 4);
    memcpy(&v->fade, raw + 0x14c, 4);
    memcpy(&v->vol, raw + 0x190, 4);
    unsigned source = 0;
    memcpy(&source, raw + 0x194, 4);
    float range = 0.0f;
    memcpy(&range, raw + 0xf0, 4);
    if (filter) {
        read_local(filter + 0x20, &v->filter, 1);
    }
    if (emitter && emitter > (unsigned char *)0x30) {
        read_local(emitter - 0x30 + 8, &v->emitter, 8);
    }
    scen_name(def, v->name);
    v->gain = v->pos = -1.0f;
    if (source && scen_al_getf) {
        float g = -1.0f;
        scen_al_getf(source, SCEN_AL_GAIN, &g);
        if (scen_al_error) {
            scen_al_error();
        }
        v->gain = g;
    }
    if (source && scen_al_getfv && v->dim == 3) {
        float p[3] = {0.0f, 0.0f, 0.0f};
        scen_al_getfv(source, SCEN_AL_POSITION, p);
        if (scen_al_error) {
            scen_al_error();
        }
        const float d2 = p[0] * p[0] + p[1] * p[1] + p[2] * p[2];
        if (isfinite(d2)) {
            v->pos = sqrtf(d2);
        }
    }
    v->eff = v->gain;
    if (v->mode == 1u && v->pos >= 0.0f && v->gain > 0.0f &&
        def) { /* OpenAL attenuates it: X4's curve at its position */
        float points[2u * SCEN_CURVE_MAX];
        unsigned char *first = NULL, *last = NULL;
        unsigned count = 0;
        if (!(range > 0.0f)) {
            read_local(def + 0xdc, &range, 4);
        }
        if (read_local(def + 0xe0, &first, 8) && read_local(def + 0xe8, &last, 8) && first && last > first &&
            (size_t)(last - first) <= sizeof(points) && !((size_t)(last - first) & 7u) &&
            read_local(first, points, (size_t)(last - first))) {
            count = (unsigned)((last - first) / 8u);
        }
        if (range > 0.0f && isfinite(range)) {
            v->eff = v->gain * scen_curve(points, count, range * 1000.0f, v->pos);
        }
    }
    return 1;
}

/* ---- The walk ---- */

/* Every voice of the manager's tree, counted; the playing ones (7..9) into out, at most cap, loudest kept. */
static unsigned scen_walk(unsigned char *manager, const unsigned char *vtable, scen_voice *out, unsigned cap,
                          unsigned *walked, unsigned *playing, unsigned *bad) {
    unsigned kept = 0, steps = 0;
    *walked = *playing = *bad = 0;
    unsigned char *const header = manager + SCEN_TREE;
    unsigned char *node = NULL;
    if (!read_local(header + 0x20, &node, 8)) {
        ++*bad;
        return 0;
    }
    while (node && node != header && steps++ < SCEN_WALK_MAX) {
        unsigned char *inner_header = node + 0x30, *inner = NULL;
        if (read_local(inner_header + 0x20, &inner, 8)) {
            while (inner && inner != inner_header && steps++ < SCEN_WALK_MAX) {
                unsigned char *voice = NULL;
                scen_voice v;
                if (read_local(inner + 0x20, &voice, 8) && scen_voice_read(voice, vtable, &v)) {
                    ++*walked;
                    if (v.state >= 7u && v.state <= 9u) {
                        ++*playing;
                        if (kept < cap) {
                            out[kept++] = v;
                        } else { /* the quietest kept one goes for a louder one */
                            unsigned low = 0;
                            for (unsigned i = 1; i < kept; i++) {
                                if (out[i].eff < out[low].eff) {
                                    low = i;
                                }
                            }
                            if (v.eff > out[low].eff) {
                                out[low] = v;
                            }
                        }
                    }
                } else {
                    ++*bad;
                }
                inner = scen_next(inner, inner_header);
            }
        } else {
            ++*bad;
        }
        node = scen_next(node, header);
    }
    if (!node) {
        ++*bad;
    }
    for (unsigned i = 1; i < kept; i++) {
        for (unsigned j = i; j > 0 && out[j].eff > out[j - 1].eff; j--) {
            scen_voice t = out[j];
            out[j] = out[j - 1];
            out[j - 1] = t;
        }
    }
    return kept;
}

/* ---- The answer's text ---- */

/* One voice: name:dim:mode:flags:emitter:gain:att:vol:var:fade:filter:pos:eff; ';' between voices. */
static void scen_format_voice(status_row *row, const scen_voice *v, unsigned i) {
    status_append_text(row, i ? ";" : "");
    status_append_text(row, v->name);
    status_append_text(row, ":");
    status_append_uint(row, v->dim);
    status_append_text(row, ":");
    status_append_uint(row, v->mode);
    status_append_text(row, ":");
    status_append_hex(row, v->flags);
    status_append_text(row, ":");
    status_append_hex_u64(row, v->emitter);
    status_append_text(row, ":");
    status_append_fixed(row, v->gain, 4);
    status_append_text(row, ":");
    status_append_fixed(row, v->att, 3);
    status_append_text(row, ":");
    status_append_fixed(row, v->vol, 3);
    status_append_text(row, ":");
    status_append_fixed(row, v->var, 3);
    status_append_text(row, ":");
    status_append_fixed(row, v->fade, 3);
    status_append_text(row, ":");
    status_append_uint(row, v->filter);
    status_append_text(row, ":");
    status_append_fixed(row, v->pos, 0);
    status_append_text(row, ":");
    status_append_fixed(row, v->eff, 4);
}
static int scen_format(const scen_voice *v, unsigned kept, unsigned walked, unsigned playing, unsigned bad,
                       const uint32_t counts[2], const float cls[21], char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_uint(&row, "n", walked);
    status_uint(&row, "play", playing);
    status_uint(&row, "s2", counts[0]);
    status_uint(&row, "s3", counts[1]);
    status_uint(&row, "bad", bad);
    status_key(&row, "cls");
    if (!status_fits(&row)) {
        return 0;
    }
    for (unsigned i = 0; i < 21; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_general(&row, cls[i], 3);
        if (!status_fits(&row)) {
            return 0;
        }
    }
    status_key(&row, "v");
    if (!status_fits(&row)) {
        return 0;
    }
    for (unsigned i = 0; i < kept; i++) {
        const status_mark mark = status_mark_here(&row);
        scen_format_voice(&row, &v[i], i);
        if (!status_keep_whole_or_clear(&row, mark, 0)) {
            break; /* the loudest that fit (the cut entry's part taken back) */
        }
    }
    return status_length(&row);
}

/* ---- The Lua function ---- */

/* gate.sound_census(max): the answer, or nil. */
static int lua_sound_census(lua_State *L) {
    const double max = p_lua_tonumber(L, 1);
    static scen_voice voices[SCEN_MAX];
    static char out[SCEN_MAX * 160u + 512u];
    unsigned char *manager = NULL;
    uint32_t counts[2] = {0, 0};
    float cls[21];
    if (!accept_ui() || !isfinite(max) || max < 1 || max > SCEN_MAX || floor(max) != max) {
        p_lua_pushnil(L);
        return 1;
    }
    if (scen_pinned < 0) {
        scen_pinned = scen_pins_ok(image);
        if (scen_pinned == 1) {
            scen_al_getfv = scen_find_getfv((void *)scen_al_getf);
        }
    }
    if (scen_pinned != 1 || !read_local(X4P(SCEN_MANAGER), &manager, 8) || !manager) {
        p_lua_pushnil(L);
        return 1;
    }
    read_local(manager + SCEN_COUNTS, counts, 8);
    memset(cls, 0, sizeof(cls));
    read_local(X4P(SCEN_CLASS_A), cls, 28);
    read_local(X4P(SCEN_CLASS_B), cls + 7, 28);
    read_local(X4P(SCEN_CLASS_C), cls + 14, 28);
    unsigned walked, playing, bad;
    const unsigned kept =
            scen_walk(manager, X4P(SCEN_VOICE_VTABLE), voices, (unsigned)max, &walked, &playing, &bad);
    const int n = scen_format(voices, kept, walked, playing, bad, counts, cls, out, sizeof(out));
    if (n <= 0) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
