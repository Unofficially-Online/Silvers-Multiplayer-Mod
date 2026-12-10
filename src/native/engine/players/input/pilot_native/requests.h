/* Pilot native, part: the PlayerController's own requests, recorded on the pathing workers (pilot_inputs'
 * record type), and this thread's game time from X4's thread-local block. */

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
