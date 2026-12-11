/* Pilot stock, part: slot 1's aim of a frame, as a point in its ship's frame (the capture side). */

/* ---- Frames ---- */

/* Point p in from's frame into to's frame (t from pstk_fn.transform): pos + p.x*ax + p.y*ay + p.z*az. */
static void pstk_apply(const float t[16], const float p[3], float out[3]) {
    for (unsigned i = 0; i < 3; i++) {
        out[i] = t[i] + p[0] * t[4 + i] + p[1] * t[8 + i] + p[2] * t[12 + i];
    }
}
static void pstk_identity(float t[16]) {
    memset(t, 0, 64);
    t[4] = 1.0f;
    t[9] = 1.0f;
    t[14] = 1.0f;
}
static unsigned char *pstk_ship_of(unsigned char *player) {
    void *slot = NULL;
    if (!player || !pstk_fn.ship) {
        return NULL;
    }
    pstk_fn.ship(player, &slot);
    return (unsigned char *)slot;
}
/* The PSTK_AIM_ZONE_CLASS ancestor X4's aim transforms the pick from (up the parent chain). */
static unsigned char *pstk_zone_native(unsigned char *player) {
    unsigned char *c = NULL;
    if (!player || !read_local(player + 0x70, &c, 8)) {
        return NULL;
    }
    for (unsigned depth = 0; c && depth < 32; depth++) {
        void **vt = NULL;
        if (!read_local(c, &vt, 8) || !vt) {
            return NULL;
        }
        if (((unsigned char (*)(void *, int))vt[0x11e8 / 8])(c, PSTK_AIM_ZONE_CLASS)) {
            return c;
        }
        if (!read_local(c + 0x70, &c, 8)) {
            return NULL;
        }
    }
    return NULL;
}

/* ---- The aim sample ---- */

/* Slot 1's aim of this frame (capturing client, Lua, after X4's camera pick): what X4's aim would aim at, as
 * a point in the ship's frame, and the mouse steering flag. */
static int pstk_aim_sample(float out[3], unsigned char *steer) {
    unsigned char *player = pnat_player(), *ship = pstk_ship_of(player), *picked = NULL, *input = NULL;
    float distance = -1.0f, p[4] = {0}, t[16];
    if (!player || !ship || !read_local(X4B(pnat_base, PNAT_INPUT), &input, 8) || !input ||
        !pstk_fn.transform || !pstk_fn.ray || !pstk_fn.zone || !read_local(player + 0x6c80, &distance, 4) ||
        !read_local(player + 0x6c88, &picked, 8) || !read_local(input + 0x9053, steer, 1)) {
        return 0;
    }
    if (!(distance < 0.0f) && picked && picked != ship) {
        unsigned char *zone = pstk_fn.zone(player);
        if (!zone || !read_local(player + 0x6c60, p, 16)) {
            return 0;
        }
        pstk_identity(t);
        pstk_fn.transform(zone, t, ship, 0);
        pstk_apply(t, p, out);
    } else {
        pstk_fn.ray(player, p, ship, 0);
        memcpy(out, p, 12);
    }
    *steer = *steer != 0;
    return isfinite(out[0]) && isfinite(out[1]) && isfinite(out[2]);
}
/* Slot 1's aim of this frame for the record: 1 sampled, 0 not readable, -1 no focus (neutral: straight
 * ahead). */
static int pstk_aim_take(float aim[3], unsigned char *steer) {
    if (!pstk_focused()) {
        InterlockedIncrement64(&pstk_aim_unfocused);
        return -1;
    }
    return pstk_aim_sample(aim, steer);
}
