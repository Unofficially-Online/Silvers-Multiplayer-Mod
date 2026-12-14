/* Anark watch: times X4's Anark UI scene updates per scene, by name (measurement, Windows gate).
 * Most of the cost of X4's UI step is these updates, and this names which scenes a step pays for.
 * Use it when the UI step grows: each ANARK_WATCH row lists the costliest scenes since the last row.
 * Turn on: native_gate_anark_watch = true, off by default. The perfchat action test sets it.
 * Limits: client local, it only times calls. A half whose vtable entry is not X4's own function is left out.
 * History: docs/native/history/anark_watch.md */

/* How it works.
 * X4's UI step runs two loops once a step: the gameface's presentation players (slot 1 of each) and
 * the scene manager's scenes (slot 5 of each). Both vtable entries point at a wrapper that times the call
 * and adds it to the object's line, named once by the presentation's file. Nothing else of X4's changes. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/watches/lua/anark_watch_lua.h.
 *   ankw_arm()                  lua_anark_watch: the probe arms it at its first status tick
 *   ankw_scene(scene)           called by X4 for every Anark scene, in the UI step (slot 6, MoveWorker)
 *   ankw_pres(player, frame)    called by X4 for every presentation player, in the same UI step
 *   ankw_status(out, size)      lua_anark_watch_status: the ANARK_WATCH row; it starts a new window
 *   ankw_restore()              meant for the stop: puts both vtable entries back (no caller today) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_anark_watch   measurement, off: true arms both halves at the probe's first status tick
 *   Stop reason: none. A half that cannot be swapped in is left out and named in why=.
 *   Status: ankw_status, the ANARK_WATCH row; perf tools parse its top= list. */

/* ---- X4's two vtable entries ---- */

#define ANKW_SCENE_VT 0x2bc0e10u /* UI::XAnark::AnarkScene */
#define ANKW_SCENE_SLOT 5u
#define ANKW_SCENE_FN 0x13aa510u
#define ANKW_PRES_VT 0x2ca2980u /* the gameface's presentation players */
#define ANKW_PRES_SLOT 1u
#define ANKW_PRES_FN 0x138f2c0u

/* ---- Lines and state ---- */

#define ANKW_LINES 128u
#define ANKW_TOP 10u
typedef struct {
    void *obj;
    unsigned kind;
    uint64_t calls, us, max_us, all_us;
    char name[48];
} ankw_line;
/* One line per object, made and summed on the MoveWorker in slot 6; read and reset by the status (UI thread).
 * No lock: a status during slot 6 can lose one call's time. */
static ankw_line ankw_lines[ANKW_LINES];
/* Arming state (UI thread): which half is in, why one is not, X4's two functions. */
static int ankw_installed[2];
static const char *ankw_why = "-";
static uint64_t ankw_full, ankw_window_from; /* objects without a free line; the window's first step */
typedef void (*ankw_scene_fn)(void *scene);
typedef void (*ankw_pres_fn)(void *player, uint32_t frame);
static ankw_scene_fn ankw_scene_orig;
static ankw_pres_fn ankw_pres_orig;

/* ---- Names ---- */

/* A readable path-like text at p ('ui' and a '/' or '\'): its last part into out. */
static int ankw_text(const unsigned char *p, char *out, size_t capacity) {
    char buf[96];
    if (!p || !sample_read(p, buf, sizeof(buf) - 1)) {
        return 0;
    }
    buf[sizeof(buf) - 1] = 0;
    size_t n = 0;
    while (n < sizeof(buf) - 1 && buf[n] >= 32 && buf[n] < 127) {
        n++;
    }
    if (n < 8 || buf[n] != 0 ||
        (!strstr(buf, ".bgf") && !strstr(buf, ".xpl") && !strstr(buf, "ui/") && !strstr(buf, "ui\\"))) {
        return 0;
    }
    const char *last = buf;
    for (const char *c = buf; *c; c++) {
        if (*c == '/' || *c == '\\') {
            last = c + 1;
        }
    }
    snprintf(out, capacity, "%s", *last ? last : buf);
    for (char *c = out; *c; c++) {
        if (*c == ' ' || *c == ',' || *c == ':' || *c == '=') {
            *c = '_';
        }
    }
    return 1;
}
/* An object's name: the presentation's file, else its kind and address. */
static void ankw_name(const unsigned char *obj, unsigned kind, char *out, size_t capacity) {
    snprintf(out, capacity, "%c%llx", kind ? 's' : 'p', (unsigned long long)((uintptr_t)obj & 0xffffffu));
    if (kind) { /* a scene: through its presentation */
        unsigned char *pres = NULL, *path = NULL;
        if (sample_read(obj + 8, &pres, 8) && pres && sample_read(pres + 8, &path, 8) &&
            ankw_text(path, out, capacity)) {
            return;
        }
    }
    /* A presentation player: a path among its first pointers, or one level below them. */
    for (size_t off = 8; off < 0x300; off += 8) {
        unsigned char *p = NULL, *q = NULL;
        if (!sample_read(obj + off, &p, 8) || !p) {
            continue;
        }
        if (ankw_text(p, out, capacity)) {
            return;
        }
        if (sample_read(p + 8, &q, 8) && q && ankw_text(q, out, capacity)) {
            return;
        }
    }
}

/* ---- Timing ---- */

/* The object's line, made and named at its first call; NULL when the table is full. */
static ankw_line *ankw_line_of(void *obj, unsigned kind) {
    size_t at = ((uintptr_t)obj >> 4) % ANKW_LINES;
    for (unsigned i = 0; i < ANKW_LINES; i++, at = (at + 1) % ANKW_LINES) {
        ankw_line *l = &ankw_lines[at];
        if (l->obj == obj && l->kind == kind) {
            return l;
        }
        if (!l->obj) {
            l->obj = obj;
            l->kind = kind;
            ankw_name((const unsigned char *)obj, kind, l->name, sizeof(l->name));
            return l;
        }
    }
    ++ankw_full;
    return NULL;
}
/* Adds one call, begun at a, to the object's line. */
static void ankw_note(void *obj, unsigned kind, LARGE_INTEGER a) {
    LARGE_INTEGER b, f;
    QueryPerformanceCounter(&b);
    QueryPerformanceFrequency(&f);
    ankw_line *l = ankw_line_of(obj, kind);
    if (!l || !f.QuadPart) {
        return;
    }
    const uint64_t us = (uint64_t)((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart);
    ++l->calls;
    l->us += us;
    l->all_us += us;
    if (us > l->max_us) {
        l->max_us = us;
    }
}
/* The two wrappers X4 calls through the swapped entries: X4's own update, timed. */
static void ankw_scene(void *scene) {
    LARGE_INTEGER a;
    QueryPerformanceCounter(&a);
    ankw_scene_orig(scene);
    ankw_note(scene, 1, a);
}
static void ankw_pres(void *player, uint32_t frame) {
    LARGE_INTEGER a;
    QueryPerformanceCounter(&a);
    ankw_pres_orig(player, frame);
    ankw_note(player, 0, a);
}

/* ---- Install and restore ---- */

/* One vtable entry from X4's function to ours (on) or back, by compare-and-swap: 1 when it held the old. */
static int ankw_swap(size_t vt, unsigned slot, size_t fn, void *to, int on) {
    void *volatile *entry = (void *volatile *)(X4P(vt) + 8u * slot);
    void *x4 = (void *)X4P(fn);
    void *from = on ? x4 : to, *want = on ? to : x4;
    DWORD old, ignored;
    if (!VirtualProtect((void *)entry, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    const int ok = InterlockedCompareExchangePointer(entry, want, from) == from;
    VirtualProtect((void *)entry, 8, old, &ignored);
    return ok;
}
/* gate.anark_watch(1): both entries, each when it holds X4's own function; else that half stays out. */
static int ankw_arm(void) {
    if (!pnat_base || !image) {
        ankw_why = "no_image";
        return 0;
    }
    if (!ankw_installed[1]) {
        ankw_scene_orig = (ankw_scene_fn)(void *)X4P(ANKW_SCENE_FN);
        if (ankw_swap(ANKW_SCENE_VT, ANKW_SCENE_SLOT, ANKW_SCENE_FN, (void *)ankw_scene, 1)) {
            ankw_installed[1] = 1;
        } else {
            ankw_why = "scene_entry";
        }
    }
    if (!ankw_installed[0]) {
        ankw_pres_orig = (ankw_pres_fn)(void *)X4P(ANKW_PRES_FN);
        if (ankw_swap(ANKW_PRES_VT, ANKW_PRES_SLOT, ANKW_PRES_FN, (void *)ankw_pres, 1)) {
            ankw_installed[0] = 1;
        } else {
            ankw_why = "pres_entry";
        }
    }
    ankw_window_from = stats.issued;
    return ankw_installed[0] || ankw_installed[1];
}
/* Both entries back to X4's functions. */
static void ankw_restore(void) {
    for (unsigned k = 0; k < 2; k++) {
        if (ankw_installed[k] &&
            ankw_swap(k ? ANKW_SCENE_VT : ANKW_PRES_VT, k ? ANKW_SCENE_SLOT : ANKW_PRES_SLOT,
                      k ? ANKW_SCENE_FN : ANKW_PRES_FN, k ? (void *)ankw_scene : (void *)ankw_pres, 0)) {
            ankw_installed[k] = 0;
        }
    }
}

/* ---- Status ---- */

/* The window since the last status: steps, objects seen, the top by time, then a new window.
 * The top list is name:kind:calls:us:max_us. */
static int ankw_status(char *out, size_t capacity) {
    const uint64_t steps = stats.issued > ankw_window_from ? stats.issued - ankw_window_from : 0;
    unsigned seen = 0;
    uint64_t total = 0;
    for (unsigned i = 0; i < ANKW_LINES; i++) {
        if (ankw_lines[i].obj) {
            ++seen;
            total += ankw_lines[i].us;
        }
    }
    status_row row = status_begin(out, capacity);
    status_key(&row, "installed");
    status_append_int(&row, ankw_installed[0]);
    status_append_text(&row, "/");
    status_append_int(&row, ankw_installed[1]);
    status_text(&row, "why", ankw_why);
    status_u64(&row, "steps", steps);
    status_uint(&row, "objects", seen);
    status_u64(&row, "full", ankw_full);
    status_u64(&row, "us", total);
    status_key(&row, "top");
    unsigned char taken[ANKW_LINES];
    memset(taken, 0, sizeof(taken));
    for (unsigned t = 0; t < ANKW_TOP && status_fits(&row); t++) {
        int best = -1;
        for (unsigned i = 0; i < ANKW_LINES; i++) {
            if (ankw_lines[i].obj && !taken[i] && ankw_lines[i].us &&
                (best < 0 || ankw_lines[i].us > ankw_lines[best].us)) {
                best = (int)i;
            }
        }
        if (best < 0) {
            break;
        }
        taken[best] = 1;
        const ankw_line *l = &ankw_lines[best];
        status_append_text(&row, t ? "," : "");
        status_append_text(&row, l->name);
        status_append_text(&row, ":");
        status_append_char(&row, l->kind ? 's' : 'p');
        status_append_text(&row, ":");
        status_append_u64(&row, l->calls);
        status_append_text(&row, ":");
        status_append_u64(&row, l->us);
        status_append_text(&row, ":");
        status_append_u64(&row, l->max_us);
    }
    for (unsigned i = 0; i < ANKW_LINES; i++) {
        ankw_lines[i].calls = ankw_lines[i].us = ankw_lines[i].max_us = 0;
    }
    ankw_window_from = stats.issued;
    return status_end(&row);
}
