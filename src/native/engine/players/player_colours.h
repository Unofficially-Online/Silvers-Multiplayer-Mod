/* Player colours: every other player, its figure on foot and its fleet in that player's colour on this PC.
 * Three X4 entries go through a near page: the HUD's relation answer, Anark's getElapsedTime (it puts the
 * colours into the target system's own Lua once) and the map and radar icon colour. Presentation only.
 * Turn on: native_gate_player_colours = true (default; needs player_groups, UI replay; Windows gate).
 * Limits: a failed chunk refuses the HUD part for the session (X4's colours stay).
 * History: docs/native/history/player_colours.md */

/* Entry points.
 *   gate.player_colours(1, chunk, colours)   tools/dev/native_gate_probe.lua at arming (UI thread)
 *   gate.player_colours_set('id:code,...')   the probe, whenever this client's set changes (UI thread)
 *   gate.player_colours_status()             the PLAYER_COLOURS status row
 *   pcol_restore()                           players/input/pilot_native.h at the stop
 *   pcol_overlaps, pcol_unpatch_copy         core/gate.c: other modules' pins read X4's bytes, not ours
 *   pcol_lua_api(), pcol_lua                 presentation/ui/hud_boxes.h: the Lua API of X4's runtime
 *   pcol_rel4_hook, pcol_elapsed_hook, pcol_map_hook   called by X4 through the page (UI thread) */

/* Switches.
 *   native_gate_player_colours   default on; needs native_gate_player_groups and native_gate_ui_replay */

/* ---- X4 code: the three entries, their pins and the page ---- */

#define PCOL_REL4 0xb06640u /* GetRelationStatus4: rcx the answer (RelationDetails2), rdx the component */
#define PCOL_REL4_SIZE 0x70u
#define PCOL_REL4_SHA "c2f7cdff9a5b7a345c481a530e9047c10bc10f485003d76f96d82d9e2e4056ae"
#define PCOL_REL4_HEAD 6u /* push rbp; push rsi; push rdi; push r14 */
static const unsigned char pcol_rel4_head[PCOL_REL4_HEAD] = {0x40, 0x55, 0x56, 0x57, 0x41, 0x56};
#define PCOL_ELAPSED 0x13a28d0u /* the Anark scripts' getElapsedTime (lua_CFunction) */
#define PCOL_ELAPSED_SIZE 0x40u
#define PCOL_ELAPSED_SHA "56f21c5c3f4e83d27cfb26b1c4e2a6b2132b234018ea1e3dc96d251e58a33d89"
#define PCOL_ELAPSED_HEAD 5u /* mov [rsp+8],rbx */
static const unsigned char pcol_elapsed_head[PCOL_ELAPSED_HEAD] = {0x48, 0x89, 0x5c, 0x24, 0x08};
/* lea rdx,[getElapsedTime] ... lea r8,["getElapsedTime"]: its registration */
#define PCOL_ELAPSED_REG 0x13a2e9au
#define PCOL_ELAPSED_NAME_REG 0x13a2eaeu
#define PCOL_MAP 0xdb6770u /* U::UniverseMapBehavior's icon colour (the map, the HUD radar) */
#define PCOL_MAP_HEAD 5u /* push rbx; push rdi; push r13 */
static const unsigned char pcol_map_head[PCOL_MAP_HEAD] = {0x40, 0x53, 0x57, 0x41, 0x55};
#define PCOL_MAP_RELATIONS 0xdb6909u /* its relation colours: palette +0x40..+0x88, to its last ret */
#define PCOL_MAP_RELATIONS_SIZE 0xf4u
#define PCOL_MAP_RELATIONS_SHA "f08094dd13b488a7bcd6c4dbcd8c1dbd298c16080e701558b7379a3dc03f610f"
#define PCOL_PALETTE_FIRST 0x40u
#define PCOL_PALETTE_LAST 0x88u
/* This module's own near page. */
#define PCOL_REL4_STUB 0x00u
#define PCOL_REL4_TRAMPOLINE 0x20u
#define PCOL_ELAPSED_STUB 0x40u
#define PCOL_ELAPSED_TRAMPOLINE 0x60u
#define PCOL_MAP_STUB 0x80u
#define PCOL_MAP_TRAMPOLINE 0xa0u
#define PCOL_PAGE_USED 0xc0u
#define PCOL_MAX 64u /* objects in the set */
#define PCOL_CODES 16u /* 1..8 a slot's own objects, 9..16 its fleet */
#define PCOL_STATUS_BASE 6 /* the target system's status for code c: 6 + c (config.relationColor[7 + c]) */
#define PCOL_CHUNK_MAX 8192u
#define PCOL_MARKER "X4LAN_PCOLOUR"

/* ---- Types: LuaJIT's debug record, X4's relation answer, the Lua API ---- */

/* LuaJIT's lua_Debug (Lua 5.1's public part, LUA_IDSIZE 60, then LuaJIT's i_ci), with room to spare. */
typedef struct {
    int event;
    const char *name, *namewhat, *what, *source;
    int currentline, nups, linedefined, lastlinedefined;
    char short_src[60];
    int i_ci;
    unsigned char spare[64];
} pcol_debug;
typedef struct {
    int status, value, led;
    unsigned char boosted;
    const char *faction;
} pcol_relation; /* RelationDetails2 */
typedef pcol_relation *(*pcol_rel4_fn)(pcol_relation *out, uint64_t component, const char *connection);
typedef int (*pcol_cfn)(lua_State *L);
typedef uint64_t (*pcol_map_fn)(void *behavior, uint64_t *out, unsigned char *object,
                                const unsigned char *palette);
/* The Lua API of X4's runtime (lua51_64.dll), for the target system's state. */
static struct {
    int (*gettop)(lua_State *);
    void (*settop)(lua_State *, int);
    int (*getstack)(lua_State *, int, pcol_debug *);
    int (*getinfo)(lua_State *, const char *, pcol_debug *);
    void (*getfenv)(lua_State *, int);
    int (*setfenv)(lua_State *, int);
    void (*getfield)(lua_State *, int, const char *);
    int (*type)(lua_State *, int);
    void (*pushvalue)(lua_State *, int);
    void (*rawgeti)(lua_State *, int, int);
    int (*loadbuffer)(lua_State *, const char *, size_t, const char *);
    int (*pcall)(lua_State *, int, int, int);
    const char *(*tolstring)(lua_State *, int, size_t *);
} pcol_lua;
#define PCOL_LUA_TNUMBER 3
#define PCOL_LUA_TTABLE 5

/* ---- State ---- */

static unsigned char *pcol_page;
static int pcol_armed, pcol_rel4_installed, pcol_elapsed_installed, pcol_map_installed, pcol_hud_refused;
static unsigned char pcol_rel4_patched[5], pcol_elapsed_patched[5], pcol_map_patched[5];
static volatile uint64_t pcol_ids[PCOL_MAX];
static volatile unsigned char pcol_codes[PCOL_MAX];
static volatile LONG pcol_count;
static uint32_t pcol_rgb[PCOL_CODES + 1]; /* 0x00RRGGBB per code */
static char pcol_chunk[PCOL_CHUNK_MAX];
static size_t pcol_chunk_size;
static volatile LONG pcol_hud_ok; /* the last getElapsedTime caller's environment holds the entries */
static volatile LONG64 pcol_sets, pcol_checks, pcol_injected, pcol_inject_failed, pcol_rel_hits,
        pcol_rel_held, pcol_map_hits, pcol_map_kept;
static const char *pcol_why = "-";
static char pcol_error[96];
static const char pcol_no_faction[1] = "";
static pcol_rel4_fn pcol_rel4_original; /* tests: X4's functions' stand-ins */
static pcol_cfn pcol_elapsed_original;
static pcol_map_fn pcol_map_original;

/* ---- The set and the configuration ---- */

/* The code of an object of the set (its runtime ID), 0 for every other one. The hooks may read while the
 * probe writes: the count goes to 0 first and to the new length last. */
static unsigned pcol_code_of(uint64_t id) {
    LONG n = pcol_count;
    if (n <= 0 || !id) {
        return 0;
    }
    for (LONG i = 0; i < n && i < (LONG)PCOL_MAX; i++) {
        if (pcol_ids[i] == id) {
            return pcol_codes[i];
        }
    }
    return 0;
}
/* This client's set, whole: "id:code,id:code,..." (decimal runtime IDs, codes 1..16; '' clears it). 1
 * taken; 0 refused (malformed, a code out of range, too many), and the old set stays. */
static int pcol_set_text(const char *text) {
    uint64_t ids[PCOL_MAX];
    unsigned char codes[PCOL_MAX];
    unsigned n = 0;
    if (!text) {
        return 0;
    }
    while (*text) {
        char *end = NULL;
        unsigned long long id = strtoull(text, &end, 10), code;
        if (end == text || *end != ':' || !id || n >= PCOL_MAX) {
            return 0;
        }
        text = end + 1;
        code = strtoull(text, &end, 10);
        if (end == text || code < 1 || code > PCOL_CODES) {
            return 0;
        }
        ids[n] = (uint64_t)id;
        codes[n++] = (unsigned char)code;
        text = end;
        if (*text == ',') {
            text++;
            if (!*text) {
                return 0;
            }
        } else if (*text) {
            return 0;
        }
    }
    InterlockedExchange(&pcol_count, 0);
    for (unsigned i = 0; i < n; i++) {
        pcol_ids[i] = ids[i];
        pcol_codes[i] = codes[i];
    }
    InterlockedExchange(&pcol_count, (LONG)n);
    InterlockedIncrement64(&pcol_sets);
    return 1;
}
/* The chunk for the target system's environment and the 16 colours for the map and the radar ("rrggbb,..."
 * in code order), given before the arm. 1 taken. */
static int pcol_configure(const char *chunk, size_t size, const char *colours) {
    uint32_t rgb[PCOL_CODES + 1] = {0};
    if (pcol_armed || !chunk || !size || size >= PCOL_CHUNK_MAX || !colours) {
        return 0;
    }
    for (unsigned code = 1; code <= PCOL_CODES; code++) {
        char *end = NULL;
        unsigned long value = strtoul(colours, &end, 16);
        if (end != colours + 6 || value > 0xffffffu) {
            return 0;
        }
        rgb[code] = (uint32_t)value;
        colours = end;
        if (code < PCOL_CODES) {
            if (*colours != ',') {
                return 0;
            }
            colours++;
        }
    }
    if (*colours) {
        return 0;
    }
    memcpy(pcol_chunk, chunk, size);
    pcol_chunk[size] = 0;
    pcol_chunk_size = size;
    memcpy(pcol_rgb, rgb, sizeof(rgb));
    return 1;
}

/* ---- The target system's relation answer ---- */

static __attribute__((noinline)) pcol_relation *pcol_rel4_hook(pcol_relation *out, uint64_t component,
                                                               const char *connection) {
    pcol_relation *r = (pcol_rel4_original ? pcol_rel4_original
                                           : (pcol_rel4_fn)(void *)(pcol_page + PCOL_REL4_TRAMPOLINE))(
            out, component, connection);
    unsigned code;
    if (!out || out->status < 0 || out->status > PCOL_STATUS_BASE || !(code = pcol_code_of(component)) ||
        GetCurrentThreadId() != ui_thread) {
        return r;
    }
    if (!pcol_hud_ok) {
        InterlockedIncrement64(&pcol_rel_held);
        return r;
    }
    out->status = PCOL_STATUS_BASE + (int)code;
    out->faction = pcol_no_faction;
    InterlockedIncrement64(&pcol_rel_hits);
    return r;
}
/* ---- The target system's own Lua: its entries for the new statuses ---- */

/* The caller of getElapsedTime: 1 when its environment holds the entries (after this call's injection, if it
 * is a target system's that has none yet). Every value it pushes is gone at its return. */
static int pcol_hud_check(lua_State *L) {
    pcol_debug ar;
    int ok = 0;
    if (!pcol_lua.gettop || !L) {
        return 0;
    }
    InterlockedIncrement64(&pcol_checks);
    const int top = pcol_lua.gettop(L);
    memset(&ar, 0, sizeof(ar));
    if (pcol_lua.getstack(L, 1, &ar) && pcol_lua.getinfo(L, "f", &ar)) { /* top+1: the calling function */
        pcol_lua.getfenv(L, -1); /* top+2: its environment */
        if (pcol_lua.type(L, top + 2) == PCOL_LUA_TTABLE) {
            pcol_lua.getfield(L, top + 2, PCOL_MARKER);
            if (pcol_lua.type(L, -1) == PCOL_LUA_TNUMBER) {
                ok = 1;
            } else if (!pcol_hud_refused) {
                /* a target system's: config.relationColor[6] (the player's own property) is a table */
                pcol_lua.settop(L, top + 2);
                pcol_lua.getfield(L, top + 2, "config");
                if (pcol_lua.type(L, -1) == PCOL_LUA_TTABLE) {
                    pcol_lua.getfield(L, -1, "relationColor");
                    if (pcol_lua.type(L, -1) == PCOL_LUA_TTABLE) {
                        pcol_lua.rawgeti(L, -1, 6);
                        if (pcol_lua.type(L, -1) == PCOL_LUA_TTABLE) {
                            pcol_lua.settop(L, top + 2);
                            int failed = pcol_lua.loadbuffer(L, pcol_chunk, pcol_chunk_size,
                                                             "=x4lan_player_colours");
                            if (!failed) {
                                pcol_lua.pushvalue(L, top + 2);
                                pcol_lua.setfenv(L, -2);
                                failed = pcol_lua.pcall(L, 0, 0, 0);
                            }
                            if (failed) {
                                size_t n = 0;
                                const char *text = pcol_lua.tolstring ? pcol_lua.tolstring(L, -1, &n) : NULL;
                                snprintf(pcol_error, sizeof(pcol_error), "%.*s", (int)(n < 80 ? n : 80),
                                         text ? text : "?");
                                pcol_hud_refused = 1;
                                pcol_why = "chunk";
                                InterlockedIncrement64(&pcol_inject_failed);
                            } else {
                                pcol_lua.settop(L, top + 2);
                                pcol_lua.getfield(L, top + 2, PCOL_MARKER);
                                ok = pcol_lua.type(L, -1) == PCOL_LUA_TNUMBER;
                                if (ok) {
                                    InterlockedIncrement64(&pcol_injected);
                                } else {
                                    pcol_hud_refused = 1;
                                    pcol_why = "marker";
                                    InterlockedIncrement64(&pcol_inject_failed);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    pcol_lua.settop(L, top);
    return ok && !pcol_hud_refused;
}
/* presentation/ui/hud_boxes.h: the target system's Lua for the boxes of every frame */
static void hbox_note(lua_State *L);
static __attribute__((noinline)) int pcol_elapsed_hook(lua_State *L) {
    if (pcol_armed && GetCurrentThreadId() == ui_thread) {
        InterlockedExchange(&pcol_hud_ok, pcol_hud_check(L));
        hbox_note(L);
    }
    return (pcol_elapsed_original ? pcol_elapsed_original
                                  : (pcol_cfn)(void *)(pcol_page + PCOL_ELAPSED_TRAMPOLINE))(L);
}
/* ---- The map's and the radar's icon colour ---- */

static __attribute__((noinline)) uint64_t pcol_map_hook(void *behavior, uint64_t *out, unsigned char *object,
                                                        const unsigned char *palette) {
    uint64_t r =
            (pcol_map_original ? pcol_map_original : (pcol_map_fn)(void *)(pcol_page + PCOL_MAP_TRAMPOLINE))(
                    behavior, out, object, palette);
    uint64_t id, colour, entry;
    unsigned code;
    if (pcol_count <= 0 || !out || !object || !palette) {
        return r;
    }
    memcpy(&id, object + 8, 8);
    if (!(code = pcol_code_of(id))) {
        return r;
    }
    colour = *out;
    for (unsigned at = PCOL_PALETTE_FIRST; at <= PCOL_PALETTE_LAST; at += 8) {
        memcpy(&entry, palette + at, 8);
        if (entry == colour) {
            *out = (colour & 0xffffffff00000000ULL) | (colour & 0xff000000ULL) |
                   (uint64_t)(pcol_rgb[code] & 0xffffffu);
            InterlockedIncrement64(&pcol_map_hits);
            return r;
        }
    }
    InterlockedIncrement64(&pcol_map_kept);
    return r;
}

/* ---- Pins, the page, the patches ---- */

static int pcol_pins(void) {
    int32_t rel;
    if (!pnat_base) {
        return 0;
    }
    if (memcmp(X4B(pnat_base, PCOL_REL4), pcol_rel4_head, PCOL_REL4_HEAD) ||
        !hash_ok(X4B(pnat_base, PCOL_REL4), PCOL_REL4_SIZE, PCOL_REL4_SHA)) {
        return 0;
    }
    if (memcmp(X4B(pnat_base, PCOL_ELAPSED), pcol_elapsed_head, PCOL_ELAPSED_HEAD) ||
        !hash_ok(X4B(pnat_base, PCOL_ELAPSED), PCOL_ELAPSED_SIZE, PCOL_ELAPSED_SHA)) {
        return 0;
    }
    if (memcmp(X4B(pnat_base, PCOL_MAP), pcol_map_head, PCOL_MAP_HEAD) ||
        !hash_ok(X4B(pnat_base, PCOL_MAP_RELATIONS), PCOL_MAP_RELATIONS_SIZE, PCOL_MAP_RELATIONS_SHA)) {
        return 0;
    }
    /* getElapsedTime is the function registered under that name (lea rdx,[fn]; ...; lea r8,[name]) */
    if (memcmp(X4B(pnat_base, PCOL_ELAPSED_REG), "\x48\x8d\x15", 3) ||
        memcmp(X4B(pnat_base, PCOL_ELAPSED_NAME_REG), "\x4c\x8d\x05", 3)) {
        return 0;
    }
    memcpy(&rel, X4B(pnat_base, PCOL_ELAPSED_REG) + 3, 4);
    if (X4REL(PCOL_ELAPSED_REG + 7u, rel) != PCOL_ELAPSED) {
        return 0;
    }
    memcpy(&rel, X4B(pnat_base, PCOL_ELAPSED_NAME_REG) + 3, 4);
    if (memcmp(X4B(pnat_base, PCOL_ELAPSED_NAME_REG) + 7u + (uint32_t)rel, "getElapsedTime", 15)) {
        return 0;
    }
    return ((PCOL_REL4 + 4) & ~15u) == (PCOL_REL4 & ~15u) &&
           ((PCOL_ELAPSED + 4) & ~15u) == (PCOL_ELAPSED & ~15u) &&
           ((PCOL_MAP + 4) & ~15u) == (PCOL_MAP & ~15u);
}
/* Resolved whole or not at all (a test puts its stand-ins in place first: then they stay). */
static int pcol_lua_api(void) {
    HMODULE runtime = GetModuleHandleW(L"lua51_64.dll");
    if (pcol_lua.gettop) {
        return 1;
    }
    if (!runtime) {
        return 0;
    }
    __typeof__(pcol_lua) api;
#define PCOL_RESOLVE(field, name)                      \
    api.field = (void *)GetProcAddress(runtime, name); \
    if (!api.field)                                    \
    return 0
    PCOL_RESOLVE(gettop, "lua_gettop");
    PCOL_RESOLVE(settop, "lua_settop");
    PCOL_RESOLVE(getstack, "lua_getstack");
    PCOL_RESOLVE(getinfo, "lua_getinfo");
    PCOL_RESOLVE(getfenv, "lua_getfenv");
    PCOL_RESOLVE(setfenv, "lua_setfenv");
    PCOL_RESOLVE(getfield, "lua_getfield");
    PCOL_RESOLVE(type, "lua_type");
    PCOL_RESOLVE(pushvalue, "lua_pushvalue");
    PCOL_RESOLVE(rawgeti, "lua_rawgeti");
    PCOL_RESOLVE(loadbuffer, "luaL_loadbuffer");
    PCOL_RESOLVE(pcall, "lua_pcall");
    PCOL_RESOLVE(tolstring, "lua_tolstring");
#undef PCOL_RESOLVE
    pcol_lua = api;
    return 1;
}
/* The page: each entry's stub (a jump to its hook) and trampoline (the entry's first bytes, then back). */
static void pcol_write_page(unsigned char *p) {
    memset(p, 0xcc, PCOL_PAGE_USED);
    pview_abs_jump(p + PCOL_REL4_STUB, (void *)pcol_rel4_hook);
    memcpy(p + PCOL_REL4_TRAMPOLINE, pcol_rel4_head, PCOL_REL4_HEAD);
    pview_abs_jump(p + PCOL_REL4_TRAMPOLINE + PCOL_REL4_HEAD, X4B(pnat_base, PCOL_REL4) + PCOL_REL4_HEAD);
    pview_abs_jump(p + PCOL_ELAPSED_STUB, (void *)pcol_elapsed_hook);
    memcpy(p + PCOL_ELAPSED_TRAMPOLINE, pcol_elapsed_head, PCOL_ELAPSED_HEAD);
    pview_abs_jump(p + PCOL_ELAPSED_TRAMPOLINE + PCOL_ELAPSED_HEAD,
                   X4B(pnat_base, PCOL_ELAPSED) + PCOL_ELAPSED_HEAD);
    pview_abs_jump(p + PCOL_MAP_STUB, (void *)pcol_map_hook);
    memcpy(p + PCOL_MAP_TRAMPOLINE, pcol_map_head, PCOL_MAP_HEAD);
    pview_abs_jump(p + PCOL_MAP_TRAMPOLINE + PCOL_MAP_HEAD, X4B(pnat_base, PCOL_MAP) + PCOL_MAP_HEAD);
}
static void pcol_jump(unsigned char out[5], unsigned rva, unsigned stub) {
    int32_t rel = (int32_t)((intptr_t)(pcol_page + stub) - (intptr_t)(X4B(pnat_base, rva) + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
}
static void hbox_restore(void); /* presentation/ui/hud_boxes.h */
static void pcol_restore(void) {
    hbox_restore();
    if (pcol_elapsed_installed && pview_cas(PCOL_ELAPSED, pcol_elapsed_patched, pcol_elapsed_head, 5)) {
        pcol_elapsed_installed = 0;
    }
    if (pcol_rel4_installed && pview_cas(PCOL_REL4, pcol_rel4_patched, pcol_rel4_head, 5)) {
        pcol_rel4_installed = 0;
    }
    if (pcol_map_installed && pview_cas(PCOL_MAP, pcol_map_patched, pcol_map_head, 5)) {
        pcol_map_installed = 0;
    }
    if (!pcol_elapsed_installed && !pcol_rel4_installed && !pcol_map_installed) {
        pcol_armed = 0;
        InterlockedExchange(&pcol_hud_ok, 0);
    }
}
static int pcol_arm(void) {
    DWORD old, ignored;
    if (pcol_armed) {
        return 1;
    }
    if (!pcol_chunk_size) {
        pcol_why = "unconfigured";
        return 0;
    }
    if (!pcol_lua_api()) {
        pcol_why = "lua_api";
        return 0;
    }
    if (!pcol_pins()) {
        pcol_why = "pins";
        return 0;
    }
    if (!pcol_page && !(pcol_page = pslot_alloc_page())) {
        pcol_why = "page";
        return 0;
    }
    if (!VirtualProtect(pcol_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        pcol_why = "protect";
        return 0;
    }
    pcol_write_page(pcol_page);
    if (!VirtualProtect(pcol_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        pcol_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pcol_page, PVIEW_PAGE);
    pcol_sets = pcol_checks = pcol_injected = pcol_inject_failed = pcol_rel_hits = pcol_rel_held =
            pcol_map_hits = pcol_map_kept = 0;
    pcol_hud_refused = 0;
    pcol_hud_ok = 0;
    pcol_error[0] = 0;
    pcol_why = "-";
    pcol_jump(pcol_rel4_patched, PCOL_REL4, PCOL_REL4_STUB);
    pcol_jump(pcol_map_patched, PCOL_MAP, PCOL_MAP_STUB);
    pcol_jump(pcol_elapsed_patched, PCOL_ELAPSED, PCOL_ELAPSED_STUB);
    pcol_armed = 1; /* the hooks' own test: set before the first entry turns */
    if (!pview_cas(PCOL_REL4, pcol_rel4_head, pcol_rel4_patched, 5)) {
        pcol_why = "rel4_entry";
        pcol_restore();
        pcol_armed = 0;
        return 0;
    }
    pcol_rel4_installed = 1;
    if (!pview_cas(PCOL_MAP, pcol_map_head, pcol_map_patched, 5)) {
        pcol_why = "map_entry";
        pcol_restore();
        pcol_armed = 0;
        return 0;
    }
    pcol_map_installed = 1;
    if (!pview_cas(PCOL_ELAPSED, pcol_elapsed_head, pcol_elapsed_patched, 5)) {
        pcol_why = "elapsed_entry";
        pcol_restore();
        pcol_armed = 0;
        return 0;
    }
    pcol_elapsed_installed = 1;
    return 1;
}

/* ---- Patched bytes as other modules' pins see them ---- */

/* While an entry is patched, the bytes others read through hash_ok/read_local are X4's (fp_patch_view). */
static int pcol_overlaps(const void *source, size_t bytes) {
    const unsigned char *s = (const unsigned char *)source;
    if (!pnat_base || !(pcol_rel4_installed || pcol_elapsed_installed || pcol_map_installed)) {
        return 0;
    }
    const unsigned rvas[3] = {PCOL_REL4, PCOL_ELAPSED, PCOL_MAP};
    const int on[3] = {pcol_rel4_installed, pcol_elapsed_installed, pcol_map_installed};
    for (unsigned i = 0; i < 3; i++) {
        if (on[i] && s < X4B(pnat_base, rvas[i]) + 5 && s + bytes > X4B(pnat_base, rvas[i])) {
            return 1;
        }
    }
    return 0;
}
static void pcol_unpatch_copy(const void *source, void *copy, size_t bytes) {
    const unsigned char *s = (const unsigned char *)source;
    unsigned char *c = (unsigned char *)copy;
    if (!pnat_base) {
        return;
    }
    const unsigned rvas[3] = {PCOL_REL4, PCOL_ELAPSED, PCOL_MAP};
    const int on[3] = {pcol_rel4_installed, pcol_elapsed_installed, pcol_map_installed};
    const unsigned char *heads[3] = {pcol_rel4_head, pcol_elapsed_head, pcol_map_head};
    for (unsigned i = 0; i < 3; i++) {
        if (!on[i]) {
            continue;
        }
        for (unsigned j = 0; j < 5; j++) {
            const unsigned char *at = X4B(pnat_base, rvas[i]) + j;
            if (at >= s && at < s + bytes) {
                c[at - s] = heads[i][j];
            }
        }
    }
}

/* ---- Status ---- */

static int pcol_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            "armed=%d set=%ld sets=%lld checks=%lld injected=%lld failed=%lld hud=%ld rel=%lld held=%lld map=%lld kept=%lld why=%s%s%s",
            pcol_armed, (long)pcol_count, (long long)pcol_sets, (long long)pcol_checks,
            (long long)pcol_injected, (long long)pcol_inject_failed, (long)pcol_hud_ok,
            (long long)pcol_rel_hits, (long long)pcol_rel_held, (long long)pcol_map_hits,
            (long long)pcol_map_kept, pcol_why, pcol_error[0] ? " error=" : "", pcol_error);
    return n > 0 && (size_t)n < capacity ? n : 0;
}

/* ---- Lua calls ---- */

/* gate.player_colours(1, chunk, colours) arms: the chunk for the target system's environment, the 16 map
 * colours "rrggbb,..." in code order. gate.player_colours_set('id:code,...') is this client's set. */
static int lua_player_colours(lua_State *L) {
    size_t size = 0;
    const char *chunk = p_lua_tolstring(L, 2, &size), *colours = p_lua_tolstring(L, 3, NULL);
    int ok = p_lua_tonumber(L, 1) == 1.0 && accept_ui() &&
             (pcol_armed || pcol_configure(chunk, size, colours)) && pcol_arm();
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_player_colours_set(lua_State *L) {
    size_t size = 0;
    const char *text = p_lua_tolstring(L, 1, &size);
    p_lua_pushnumber(L, accept_ui() && pcol_armed && text && size < PCOL_MAX * 24u && pcol_set_text(text));
    return 1;
}
static int lua_player_colours_status(lua_State *L) {
    char out[320];
    out[0] = 0;
    int n = srow_done("player_colours_status", out, sizeof(out), pcol_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
