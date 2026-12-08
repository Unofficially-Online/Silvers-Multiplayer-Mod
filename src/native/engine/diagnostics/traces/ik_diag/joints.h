/* IK diag part: the skeleton's IK joints (gate.ik_joints). Included by diagnostics/traces/ik_diag.h. */

/* ---- IK joints (gate.ik_joints) ---- */

/* The joints' text, written by the Lua call (UI thread). The Linux gate writes the same text. */
#define IKD_TEXT 65536u
static char ikd_text[IKD_TEXT];
static size_t ikd_used;
static int ikd_failed;
/* One joint: "group,index,value,time,rate,target", its four fields as hex words; joints space separated. */
static void ikd_visit(void *ctx, uint16_t group, uint16_t joint, unsigned char *at) {
    (void)ctx;
    uint32_t value = 0, rate = 0, target = 0;
    uint64_t time = 0;
    if (ikd_failed) {
        return;
    }
    if (!join_read(at + 0x08, &value, 4) || !join_read(at + 0x10, &time, 8) ||
        !join_read(at + 0x18, &rate, 4) || !join_read(at + 0x1c, &target, 4)) {
        ikd_failed = 1;
        return;
    }
    const int n = snprintf(ikd_text + ikd_used, IKD_TEXT - ikd_used, "%s%u,%u,%08x,%016llx,%08x,%08x",
                           ikd_used ? " " : "", (unsigned)group, (unsigned)joint, value,
                           (unsigned long long)time, rate, target);
    if (n < 0 || (size_t)n >= IKD_TEXT - ikd_used) {
        ikd_failed = 1;
        return;
    }
    ikd_used += (size_t)n;
}
/* 1 walked (ikd_text holds the joints), 0 no skeleton, -1 refused (join_ikv_why, join_ikv_seen), -2 a joint
 * unreadable or the text full. The walk is the hot join's (session/join/join_world.h join_ikv_walk). */
static int ikd_joints(unsigned char *object) {
    ikd_used = 0;
    ikd_failed = 0;
    ikd_text[0] = 0;
    const int walked = join_ikv_walk(object, ikd_visit, NULL);
    if (walked < 0) {
        return -1;
    }
    return ikd_failed ? -2 : walked;
}
/* The joints' text; "" without a skeleton, "refused why= seen=", "failed", or nil without the object. */
static int lua_ik_joints(lua_State *L) {
    const double number = p_lua_tonumber(L, 1);
    if (!accept_ui() || !isfinite(number) || number < 1 || number > 2199023255551.0 ||
        floor(number) != number) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned char *object = join_object((uint64_t)number);
    if (!object) {
        p_lua_pushnil(L);
        return 1;
    }
    const int walked = ikd_joints(object);
    char out[96];
    if (walked == -1) {
        status_row row = status_begin(out, sizeof(out));
        status_word(&row, "refused");
        status_uint(&row, "why", join_ikv_why);
        status_hex_u64(&row, "seen", join_ikv_seen);
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    } else if (walked == -2) {
        p_lua_pushlstring(L, "failed", 6);
    } else {
        p_lua_pushlstring(L, ikd_text, ikd_used);
    }
    return 1;
}
