/* Swarm seed: swarm missiles fly the same formation on every client.
 * X4 seeds the offsets of a swarm's members with the formation object's memory address, so each client
 * placed the missiles elsewhere. One byte of X4's code makes the seed depend on the member's index only.
 * On in every session (Windows gate): native_gate_swarm_seed = true (needs native_gate_pilot_stock_slots).
 * Limits: two swarms in the air at once now weave alike. History: docs/native/history/swarm_seed.md */

/* Entry points.
 *   swseed_arm()                   Lua gate.swarm_seed(1), UI thread, at start
 *   swseed_restore()               players/input/pilot_native.h's restore, at the stop
 *   swseed_status(out, capacity)   Lua gate.swarm_seed_status: the SWARM_SEED row
 * Fail closed: the function is pinned and the byte must be X4's (or ours); a foreign value stays.
 * Status: installed= why= site=.
 * The Lua methods are in determinism/random/lua/swarm_seed_lua.h. */

/* ---- The site ---- */

#define SWSEED_FN 0xe9d680u
#define SWSEED_FN_SIZE 0x14du
#define SWSEED_FN_SHA "7fbc82c9fbe274e20f47491cc4e1492f7629aed7fe546f51ee10f20f14f7679e"
#define SWSEED_SITE 0xe9d689u       /* 4c 0f af c9  imul r9, rcx */
#define SWSEED_ORIGINAL 0x4cu
#define SWSEED_PATCHED 0x4du        /* 4d 0f af c9  imul r9, r9 */
static int swseed_installed;
static const char *swseed_why = "-";

/* ---- Pin, swap, arm, restore ---- */

static unsigned char swseed_site(void) {
    unsigned char v = 0;
    read_local(X4P(SWSEED_SITE), &v, 1);
    return v;
}
/* The pinned function, whichever of the two prefixes the site holds now. */
static int swseed_pin(void) {
    unsigned char copy[SWSEED_FN_SIZE];
    if (!image || !read_local(X4P(SWSEED_FN), copy, sizeof(copy))) {
        return 0;
    }
    unsigned char *site = copy + (SWSEED_SITE - SWSEED_FN);
    if (*site != SWSEED_ORIGINAL && *site != SWSEED_PATCHED) {
        return 0;
    }
    *site = SWSEED_ORIGINAL;
    return hash_ok(copy, sizeof(copy), SWSEED_FN_SHA);
}
/* One interlocked byte write. */
static int swseed_swap(unsigned char expected, unsigned char value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(SWSEED_SITE), 1, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    const unsigned char actual = (unsigned char)_InterlockedCompareExchange8(
            (volatile char *)(X4P(SWSEED_SITE)), (char)value, (char)expected);
    VirtualProtect(X4P(SWSEED_SITE), 1, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(SWSEED_SITE), 1);
    return actual == expected;
}
/* gate.swarm_seed(1). 1: the site holds our prefix (now or already). */
static int swseed_arm(void) {
    if (swseed_installed) {
        return swseed_site() == SWSEED_PATCHED;
    }
    if (!image) {
        swseed_why = "no_image";
        return 0;
    }
    if (!swseed_pin()) {
        swseed_why = "pin";
        return 0;
    }
    if (swseed_site() != SWSEED_ORIGINAL) {
        swseed_why = "site";
        return 0;
    }
    if (!swseed_swap(SWSEED_ORIGINAL, SWSEED_PATCHED)) {
        swseed_why = "swap";
        return 0;
    }
    swseed_installed = 1;
    swseed_why = "-";
    return 1;
}
static void swseed_restore(void) {
    if (swseed_installed && swseed_swap(SWSEED_PATCHED, SWSEED_ORIGINAL)) {
        swseed_installed = 0;
    }
}

/* ---- Status ---- */

static int swseed_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", swseed_installed);
    status_text(&row, "why", swseed_why);
    status_hex_digits(&row, "site", image ? swseed_site() : 0u, 2);
    return status_length(&row);
}
