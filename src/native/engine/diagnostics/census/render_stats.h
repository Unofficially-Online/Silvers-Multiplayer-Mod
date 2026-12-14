/* Render statistics: a copy of X4's own render and effect counters, for the differential render test.
 * X4 counts LOD picks, draws, bodies queued, field passes and effects in words that nothing else reads.
 * Use it to compare what two clients' cameras draw at one spot (tools/dev/render_parity.py).
 * Turn on: no switch. gate.render_stats(first, count) answers on the UI thread when this build's pins hold.
 * Limits: X4 clears the counters every frame, so a reading here is mostly 0. The test samples from outside.
 * History: docs/native/history/render_stats.md */

/* Entry points.
 *   lua_render_stats(L)                gate.render_stats(first, count), registered in core/gate.c; called
 *                                      by the render test's op rp_look (native_gate_ui_replay_core.lua)
 *   rstats_format(words, count, ...)   the answer's text; also the module's test */

/* Switches and status: none. Read only: it never writes X4's memory or code.
 * The answer: words first..first+count-1 as hex without leading zeros, separated by commas. It is nil off
 * the UI thread, out of range, or when this build's pins do not hold. Then nothing is read. */

/* ---- The counter block and its pins ---- */

#define RSTATS_BLOCK 0x6adfc68u     /* first word read */
#define RSTATS_WORDS 75u            /* through the last counter known */
#define RSTATS_INIT 0xfa81e8u /* the block's zeroing at X4's start */
#define RSTATS_LOD_INC 0x74ffe9u /* a counter's increment in the LOD pick */
#define RSTATS_EFFECT_INC 0xd7241fu /* a counter's increment in EffectObject creation */
static const unsigned char rstats_init_pin[13] = {0x41, 0xb8, 0x90, 0x02, 0x00, 0x00, 0x48,
                                                  0x8d, 0x0d, 0x77, 0x7a, 0xb3, 0x05};
static const unsigned char rstats_inc_pin[2] = {0xff, 0x05};
/* The address that the rel32 at the end of the instruction at site (length bytes) names. */
static int rstats_target(const unsigned char *base, unsigned site, unsigned length) {
    int32_t rel;
    memcpy(&rel, X4B(base, site) + length - 4u, 4);
    return (int)X4REL(site + length, rel);
}
/* 1 when this is X4 9.00: the block's zeroing and two increments name the words this module reads. */
static int rstats_pins(const unsigned char *base) {
    if (!base) {
        return 0;
    }
    if (memcmp(X4B(base, RSTATS_INIT), X4EXPECT(RSTATS_INIT, rstats_init_pin, sizeof(rstats_init_pin)),
               sizeof(rstats_init_pin))) {
        return 0;
    }
    if (memcmp(X4B(base, RSTATS_LOD_INC), rstats_inc_pin, 2) ||
        memcmp(X4B(base, RSTATS_EFFECT_INC), rstats_inc_pin, 2)) {
        return 0;
    }
    return rstats_target(base, RSTATS_INIT + 6u, 7u) == (int)(RSTATS_BLOCK + 4u) &&
           rstats_target(base, RSTATS_LOD_INC, 6u) == (int)(RSTATS_BLOCK + 4u) &&
           rstats_target(base, RSTATS_EFFECT_INC, 6u) == (int)(RSTATS_BLOCK + 0xc0u);
}

/* ---- The answer's text ---- */

/* words as "a,1f,0,..." (hex, no leading zeros); 0 when out is too small. */
static int rstats_format(const uint32_t *words, unsigned count, char *out, size_t capacity) {
    static const char digits[] = "0123456789abcdef";
    size_t used = 0;
    if (!capacity) {
        return 0;
    }
    for (unsigned i = 0; i < count; i++) {
        char one[9];
        unsigned n = 0;
        uint32_t v = words[i];
        do {
            one[n++] = digits[v & 15u];
            v >>= 4;
        } while (v);
        if (used + (i ? 1u : 0u) + n + 1u > capacity) {
            return 0;
        }
        if (i) {
            out[used++] = ',';
        }
        while (n) {
            out[used++] = one[--n];
        }
    }
    out[used] = 0;
    return (int)used;
}

/* ---- State and the Lua function (UI thread only) ---- */

static int rstats_pinned = -1; /* -1 not checked yet, 0 refused, 1 this build */
/* gate.render_stats(first, count): the words as text, or nil. */
static int lua_render_stats(lua_State *L) {
    const double first = p_lua_tonumber(L, 1), count = p_lua_tonumber(L, 2);
    uint32_t words[RSTATS_WORDS];
    char out[RSTATS_WORDS * 9u + 1u];
    if (!accept_ui() || !isfinite(first) || !isfinite(count) || first < 0 || count < 1 ||
        floor(first) != first || floor(count) != count || first + count > RSTATS_WORDS) {
        p_lua_pushnil(L);
        return 1;
    }
    if (rstats_pinned < 0) {
        rstats_pinned = rstats_pins(image);
    }
    if (rstats_pinned != 1 ||
        !read_local(X4P(RSTATS_BLOCK) + 4u * (unsigned)first, words, 4u * (size_t)count) ||
        !rstats_format(words, (unsigned)count, out, sizeof(out))) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, strlen(out));
    return 1;
}
