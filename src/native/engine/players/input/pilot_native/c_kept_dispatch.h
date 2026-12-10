/* Pilot native, part: what X4 calls through the patches: the three dispatchers, the SPACE callback and the
 * PlayerController's own requests. */

/* ---- (4) The three InputMapping dispatchers ---- */

/* X4's dispatch re-stated: every handler of the id in turn, its successor taken before the call. A refused id
 * runs none; stock mode hands the input to pilot_stock. */
static void pnat_dispatch_action(unsigned char *map, int id) {
    InterlockedIncrement64(&pnat_dispatched[PNAT_ACTION]);
    if (pnat_mode == PNAT_MODE_STOCK) {
        pstk_dispatch(PSTK_ACTION, map, id, 0);
        return;
    }
    pnat_node *upper = NULL, *n = pnat_first((pnat_node *)map, id, &upper);
    if (!n) {
        return;
    }
    int live = pnat_is_live(), blocked = live && pnat_blocked(PNAT_ACTION, id);
    if (blocked && n != upper) {
        pnat_refuse(PNAT_ACTION, id, 1);
    }
    while (n != upper) {
        pnat_node *next = pnat_next(n);
        void *h = n->handler;
        if (blocked) {
        } else if (live && id == 0x7b && h == X4B(pnat_base, PNAT_ACTION_HANDLER)) {
            InterlockedIncrement64(&pnat_wrapped);
            pnat_action_stop(id);
        } else {
            ((void (*)(int))h)(id);
        }
        n = next;
    }
}
static void pnat_dispatch_state(unsigned char *map, int id, unsigned char active) {
    InterlockedIncrement64(&pnat_dispatched[PNAT_STATE]);
    if (pnat_mode == PNAT_MODE_STOCK) {
        pstk_dispatch(PSTK_STATE, map, id, active ? 1u : 0u);
        return;
    }
    pnat_node *upper = NULL, *n = pnat_first((pnat_node *)(map + 0x40), id, &upper);
    if (!n) {
        return;
    }
    int live = pnat_is_live(), blocked = live && pnat_blocked(PNAT_STATE, id);
    if (blocked && n != upper) {
        pnat_refuse(PNAT_STATE, id, active);
        pnat_fire_input(PNAT_STATE, id, active);
    }
    while (n != upper) {
        pnat_node *next = pnat_next(n);
        void *h = n->handler;
        if (blocked) {
        } else if (live && id >= 0xd && id <= 0x10 && h == X4B(pnat_base, PNAT_STATE_HANDLER)) {
            InterlockedIncrement64(&pnat_wrapped);
            if (id == 0xf) {
                pnat_state_window(id, active);
            } else if (id == 0x10) {
                pnat_state_reverse(id, active);
            } else {
                pnat_state_accel(id, active);
            }
        } else {
            ((void (*)(int, unsigned char))h)(id, active);
        }
        n = next;
    }
}
static void pnat_dispatch_range(unsigned char *map, int id, float value) {
    InterlockedIncrement64(&pnat_dispatched[PNAT_RANGE]);
    if (pnat_mode == PNAT_MODE_STOCK) {
        uint32_t bits;
        memcpy(&bits, &value, 4);
        pstk_dispatch(PSTK_RANGE, map, id, bits);
        return;
    }
    pnat_node *upper = NULL, *n = pnat_first((pnat_node *)(map + 0x80), id, &upper);
    if (!n) {
        return;
    }
    int live = pnat_is_live(), blocked = live && pnat_blocked(PNAT_RANGE, id);
    if (blocked && n != upper) {
        pnat_refuse(PNAT_RANGE, id, fabsf(value) >= 0.1f ? (value > 0 ? 1 : -1) : 0);
        pnat_fire_input(PNAT_RANGE, id, fabsf(value) >= 0.1f);
    }
    while (n != upper) {
        pnat_node *next = pnat_next(n);
        void *h = n->handler;
        if (blocked) {
        } else if (live && (id == 4 || id == 10) && h == X4B(pnat_base, PNAT_RANGE_HANDLER)) {
            InterlockedIncrement64(&pnat_wrapped);
            if (id == 4) {
                pnat_range_window(id, value);
            } else {
                pnat_range_wheel(id, value);
            }
        } else {
            ((void (*)(int, float))h)(id, value);
        }
        n = next;
    }
}

/* ---- (3) The SPACE context callback ---- */

/* The input side of X4's SPACE callback and of its two Steering tails, in X4's order. Flight control and
 * motion stay untouched. */
static void pnat_space(int context, unsigned char active) {
    if (context != 8) {
        return; /* X4's callback handles SPACE only */
    }
    if (!pnat_is_live()) {
        pnat_fn.space_original(context, active);
        return;
    }
    if (pnat_mode == PNAT_MODE_STOCK) {
        pstk_space(active);
        return;
    }
    volatile unsigned char *input = NULL;
    double now = 0;
    if (!read_local(X4B(pnat_base, PNAT_INPUT), (void *)&input, 8) || !input || !pnat_fn.time(&now)) {
        pnat_async_fail("space_input");
        return;
    }
    if (active) {
        double lead = *(volatile double *)(X4B(pnat_base, PNAT_LEAD));
        for (unsigned i = 0; i < 5; i++) {
            ((volatile double *)(X4B(pnat_base, PNAT_TIMERS)))[i] = now + lead;
        }
        if (input[0x9053]) {
            unsigned char *options = NULL;
            if (read_local(X4B(pnat_base, PNAT_OPTIONS), &options, 8) && options &&
                pnat_fn.option(options + 0x118, (const char *)(X4B(pnat_base, PNAT_PERSISTENT_NAME)), 0)) {
                pnat_fn.steer_mode((void *)input, (char)*PNAT_U8(PNAT_STEER_SAVED));
                pnat_fn.steer_direct((void *)input, (char)*PNAT_U8(PNAT_DIRECT_SAVED));
            }
            *PNAT_U8(PNAT_STEER_SAVED) = 0;
            *PNAT_U8(PNAT_DIRECT_SAVED) = 0;
        }
        input[0x9064] = 1;
        input[0x9062] = 1;
        InterlockedIncrement64(&pnat_space_on);
    } else {
        unsigned char was = input[0x9056];
        void **cursor = NULL;
        *PNAT_U8(PNAT_STEER_SAVED) = was;
        if (was) {
            input[0x9056] = 0;
            memcpy(&cursor, (const void *)(input + 0x8fe0), 8);
            if (cursor) {
                ((void (*)(void *, char))(*(void ***)cursor)[1])(cursor, 0);
            }
        }
        was = input[0x9058];
        *PNAT_U8(PNAT_DIRECT_SAVED) = was;
        if (was) {
            input[0x9058] = 0;
            pnat_fn.steer_reset((void *)input, 0);
            memcpy(&cursor, (const void *)(input + 0x8fe0), 8);
            if (cursor) {
                ((void (*)(void *, char))(*(void ***)cursor)[2])(cursor, 0);
            }
        }
        static const unsigned zero8[] = {0x2f4b750, 0x2f4b788, 0x2f4b720, 0x2f4b794},
                              zero4[] = {0x2f4b758, 0x2f4b728, 0x2f4b790};
        for (unsigned i = 0; i < 4; i++) {
            *(volatile uint64_t *)(X4B(pnat_base, zero8[i])) = 0;
        }
        for (unsigned i = 0; i < 3; i++) {
            *(volatile uint32_t *)(X4B(pnat_base, zero4[i])) = 0;
        }
        input[0x9064] = 0;
        for (unsigned i = 0; i < 5; i++) {
            ((volatile double *)(X4B(pnat_base, PNAT_TIMERS)))[i] = now + 0.5;
        }
        input[0x9062] = 0;
        memset(pnat_fire_held, 0, sizeof(pnat_fire_held));
        InterlockedIncrement64(&pnat_space_off);
    }
    pnat_fn.refresh((char)(pnat_fn.controller(X4B(pnat_base, PNAT_CONTROLLER_KEY)) != NULL));
}

/* ---- (6) The PlayerController's own requests ---- */

/* Recorded, and replaced by zero. */
static uintptr_t pnat_request(request_fn original, void *self, double value, int axis, double epsilon,
                              unsigned char *controller) {
    /* 0 angular, 1 linear, as request_site */
    unsigned group = (unsigned char *)self == controller + PNAT_LINEAR;
    InterlockedIncrement64(&pnat_req_calls);
    if (axis < 0 || axis > 2 || !isfinite(value)) {
        return original(self, value, axis, epsilon);
    }
    if (pnat_req_tick != stats.issued) {
        pnat_req_tick = stats.issued;
        pnat_req_mask = 0;
    }
    pnat_req_values[group * 3 + (unsigned)axis] = (float)value;
    pnat_req_mask |= 1u << (group * 3 + (unsigned)axis);
    return original(self, 0.0, axis, epsilon);
}
/* The hot path of every Steering request, pathing workers included: plain reads only. The routed controller
 * is set last at installation and cleared first. */
static unsigned char *pnat_request_owner(void *self) {
    unsigned char *controller = (unsigned char *)pnat_route_controller;
    if (!controller || ((unsigned char *)self != controller + PNAT_LINEAR &&
                        (unsigned char *)self != controller + PNAT_ANGULAR)) {
        return NULL;
    }
    return controller;
}
/* The recorded requests as fractions of the slot ship's own Agent limits: the inverse of pilot_target. */
static float pnat_fraction(float value, float limit) {
    return limit > 0 ? value / limit : 0.0f;
}
static int pnat_request_record(uint64_t tick, const float limits[8], pilot_record *r) {
    if (pnat_req_tick != tick || pnat_req_mask != 63u) {
        return 0;
    }
    static const unsigned angular[3] = {6, 5, 7};
    for (unsigned a = 0; a < 3; a++) {
        r->q[3 + a] = pilot_quantize(pnat_fraction(pnat_req_values[a], limits[angular[a]]));
    }
    r->q[0] = pilot_quantize(pnat_fraction(pnat_req_values[3], limits[3]));
    r->q[1] = pilot_quantize(pnat_fraction(pnat_req_values[4], limits[4]));
    float z = pnat_req_values[5];
    r->q[2] = pilot_quantize(z >= 0 ? pnat_fraction(z, limits[0]) : pnat_fraction(z, fabsf(limits[2])));
    r->mode |= PILOT_MODE_REQUESTS;
    InterlockedIncrement64(&pnat_req_records);
    return 1;
}
/* This thread's game time, from X4's thread-local block; 0 when the thread has none. */
static int pnat_time_tls(double *now) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (!slots || !slots[0] || !((unsigned char *)slots[0])[0x10]) {
        return 0;
    }
    memcpy(now, (unsigned char *)slots[0] + 0x300, 8);
    return isfinite(*now);
}
