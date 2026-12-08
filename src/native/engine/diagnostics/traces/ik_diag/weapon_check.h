/* IK diag part: a weapon's launch frame and arc check (gate.weapon_check). Included by
 * diagnostics/traces/ik_diag.h. */

/* ---- Weapon check (gate.weapon_check) ---- */

/* The frame and arc slots, GetLaunchPoint, the identity the pick passes, the two accepted classes. */
#define WCHK_FRAME_SLOT 0x1ec8u
#define WCHK_ARC_SLOT 0x1e38u
#define WCHK_LAUNCH_POINT 0x5bebc0u
#define WCHK_IDENTITY 0x3922360u
#define WCHK_WEAPON_VT 0x2b68278u
#define WCHK_TURRET_VT 0x2b6e910u
typedef void *(*wchk_frame_fn)(void *, void *, void *);
typedef unsigned char (*wchk_arc_fn)(void *, void *, const void *, const void *);
typedef void *(*wchk_launch_fn)(void *, unsigned);
/* Launch point 0's frame and the arc check for the target, inside a fault guard: 1, 0 refused, -1 a fault.
 * Only a U::Weapon or U::Turret whose two slots lie in the image. */
static int wchk_call(unsigned char *weapon, unsigned char *target, float frame[32], unsigned char *arc) {
    uintptr_t vt = 0, f = 0, a = 0;
    if (!join_read(weapon, &vt, 8) ||
        (vt != (uintptr_t)(X4P(WCHK_WEAPON_VT)) && vt != (uintptr_t)(X4P(WCHK_TURRET_VT))) ||
        !join_read((void *)(vt + WCHK_FRAME_SLOT), &f, 8) ||
        !join_read((void *)(vt + WCHK_ARC_SLOT), &a, 8) || f < (uintptr_t)image ||
        f >= (uintptr_t)(X4P(0x6fa9000)) || a < (uintptr_t)image || a >= (uintptr_t)(X4P(0x6fa9000))) {
        return 0;
    }
    int ok = 1;
    __try {
        void *point = ((wchk_launch_fn)(void *)(X4P(WCHK_LAUNCH_POINT)))(weapon, 0);
        ((wchk_frame_fn)(void *)f)(weapon, frame, point);
        *arc = ((wchk_arc_fn)(void *)a)(weapon, target, X4P(WCHK_IDENTITY), X4P(WCHK_IDENTITY));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = -1;
    }
    return ok;
}
/* gate.weapon_check(weapon, target): "frame=<16 hex floats> arc=<0|1>", "refused", "fault", or nil. */
static int lua_weapon_check(lua_State *L) {
    const double w = p_lua_tonumber(L, 1), t = p_lua_tonumber(L, 2);
    if (!accept_ui() || !isfinite(w) || !isfinite(t) || w < 1 || t < 1 || w > 2199023255551.0 ||
        t > 2199023255551.0) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned char *weapon = join_object((uint64_t)w), *target = join_object((uint64_t)t);
    if (!weapon || !target) {
        p_lua_pushnil(L);
        return 1;
    }
    __attribute__((aligned(16))) float frame[32];
    unsigned char arc = 0;
    char out[256];
    size_t used = 0;
    memset(frame, 0, sizeof(frame));
    const int ok = wchk_call(weapon, target, frame, &arc);
    if (ok <= 0) {
        const char *why = ok < 0 ? "fault" : "refused";
        p_lua_pushlstring(L, why, strlen(why));
        return 1;
    }
    used += (size_t)snprintf(out, sizeof(out), "frame=");
    for (unsigned i = 0; i < 16; i++) {
        uint32_t bits;
        memcpy(&bits, &frame[i], 4);
        used += (size_t)snprintf(out + used, sizeof(out) - used, "%s%08x", i ? "," : "", bits);
    }
    used += (size_t)snprintf(out + used, sizeof(out) - used, " arc=%u", (unsigned)arc);
    p_lua_pushlstring(L, out, used);
    return 1;
}
