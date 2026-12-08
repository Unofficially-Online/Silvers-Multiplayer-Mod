/* Pilot native, part: the player, the flight-control window test, and X4's authority predicate re-stated
 * and answered. */

/* ---- The live flag and the player ---- */

/* X4's byte and float globals, read and written in place. */
#define PNAT_U8(rva) ((volatile unsigned char *)(X4B(pnat_base, (rva))))
#define PNAT_F32(rva) ((volatile float *)(X4B(pnat_base, (rva))))
static int pnat_is_live(void) {
    return InterlockedCompareExchange(&pnat_live, 0, 0) != 0;
}
/* X4's player object, from the universe (or X4's stand-in record when there is no universe). */
static unsigned char *pnat_player(void) {
    unsigned char *universe = NULL, *player = NULL;
    if (!read_local(X4B(pnat_base, PNAT_UNIVERSE), &universe, 8)) {
        return NULL;
    }
    if (!read_local(universe ? universe + 0x230 : X4B(pnat_base, PNAT_UNIVERSE_NONE), &player, 8)) {
        return NULL;
    }
    return player;
}
/* The player's flight assist is not suspended and no player activity runs: then X4's throttle and its
 * PlayerController update reach neither the engine reset nor the activity stop. */
static int pnat_player_quiet(void) {
    unsigned char *player = pnat_player(), suspended = 1;
    int activity = -1;
    return player && read_local(player + 0x6aad, &suspended, 1) && !suspended &&
           read_local(player + 0x6ab4, &activity, 4) && activity == 0;
}
/* A flight-control window may open: live, no flight control, no autopilot, no highway, the player quiet. */
static int pnat_window_ok(void) {
    return pnat_is_live() && !*PNAT_U8(PNAT_FLIGHT) &&
           !*(volatile uint64_t *)(X4B(pnat_base, PNAT_AUTOPILOT)) && !*PNAT_U8(PNAT_HIGHWAY) &&
           pnat_player_quiet();
}

/* ---- (1) The authority predicate ---- */

/* X4's predicate re-stated: autopilot, or no flight control with assist outside a highway, or a ship whose
 * flag byte is clear. */
static unsigned char pnat_authority_stock(void *controller) {
    unsigned char *ship = NULL, flag = 0;
    if (*(volatile uint64_t *)(X4B(pnat_base, PNAT_AUTOPILOT))) {
        return 1;
    }
    if (!*PNAT_U8(PNAT_FLIGHT)) {
        void **vtable = *(void ***)controller;
        if (((unsigned char (*)(void *, unsigned char))vtable[49])(controller, 0) &&
            !*PNAT_U8(PNAT_HIGHWAY)) {
            return 1;
        }
    }
    if (!read_local((unsigned char *)controller + 0x28, &ship, 8) || !ship ||
        !read_local(ship + 0xd1, &flag, 1)) {
        return 1;
    }
    return !flag;
}
static int pslot_authority(void *controller, unsigned char *answer); /* players/slots/pilot_slots.h */
/* What X4 asks through the patch: a slot 2..N controller first, then the routed one, then X4's answer. */
static unsigned char pnat_authority(void *controller) {
    unsigned char answer = 0;
    if (pslot_authority(controller, &answer)) {
        return answer;
    }
    if (controller && controller == pnat_route_controller && pnat_is_live()) {
        InterlockedIncrement64(&pnat_auth_routed);
        if (!pnat_authority_stock(controller)) {
            InterlockedIncrement64(&pnat_auth_override); /* the stock answer would hand motion over */
        }
        return 1;
    }
    InterlockedIncrement64(&pnat_auth_natural);
    return pnat_authority_stock(controller);
}
/* The controller's flight assist (its vtable slot 49, argument 0). */
static unsigned char pnat_assist_of(void *controller) {
    void **vtable = *(void ***)controller;
    return ((unsigned char (*)(void *, unsigned char))vtable[49])(controller, 0);
}
