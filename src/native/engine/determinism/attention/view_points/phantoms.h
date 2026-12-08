/* View points, part: phantom players (measurement, off by default).
 * Up to 16 more view points that stand in for players who are not connected, to measure a session with more
 * players. Each phantom player rides one object of its route (saved IDs of ships or stations) and moves to
 * the route's next stop every `hop` ticks; phantom player k runs k * `stagger` ticks ahead of the first.
 * Around its ship the universe takes a player's attention; it has no input, camera, physics scene or HUD of
 * its own. The same on every PC: routes are saved IDs, the stop is a function of the tick, and whether a ship
 * still exists is simulation state. A stop whose object is gone falls to the route's next one (counted gone=
 * when none is left).
 * Turn on: native_gate_phantom_players = {hop=, stagger=, routes={{ids},..}}; needs native_gate_view_points.
 * Status: phantoms=<latched>/<players> moves=<latches with another set or zone> gone=. */

/* The live object of a saved ID through X4's component registry (as pilot_resolve asks); the runtime ID is
 * found once and kept in *runtime. Tests replace it. */
static x4_component view_extra_engine_lookup(uint64_t saved, uint64_t *runtime) {
    if (!*runtime) {
        *runtime = pilot_reverse(saved);
    }
    return x4_registry_find(*runtime);
}
static struct view_points_phantoms view_points_phantoms = {.lookup = view_extra_engine_lookup};

/* gate.view_phantoms(hop, stagger), then gate.view_phantom_route("id,id,..") once per phantom player; before
 * the first step, on the frame thread, after view_arm in 'players' mode. */
static int view_extra_arm(double hop, double stagger) {
    if (!view_installed || view_mode != VIEW_PLAYERS || stats.issued || GetCurrentThreadId() != ui_thread ||
        !isfinite(hop) || hop < 1 || hop > 1000000 || floor(hop) != hop || !isfinite(stagger) ||
        stagger < 0 || stagger > 1000000 || floor(stagger) != stagger) {
        return 0;
    }
    memset(view_points_phantoms.routes, 0, sizeof(view_points_phantoms.routes));
    memset(view_points_phantom_set.points, 0, sizeof(view_points_phantom_set.points));
    view_points_phantoms.players = view_points_phantom_set.count = 0;
    view_points_phantoms.moves = view_points_phantoms.gone = 0;
    view_points_phantoms.hop = (unsigned)hop;
    view_points_phantoms.stagger = (unsigned)stagger;
    return 1;
}
static int view_extra_route(const uint64_t *saved, unsigned stops) {
    if (!view_points_phantoms.hop || stats.issued || GetCurrentThreadId() != ui_thread || !stops ||
        stops > VIEW_EXTRA_STOPS || view_points_phantoms.players >= VIEW_EXTRA_MAX) {
        return 0;
    }
    for (unsigned i = 0; i < stops; i++) {
        if (!saved[i]) {
            return 0;
        }
    }
    view_extra_route_t *r = &view_points_phantoms.routes[view_points_phantoms.players];
    memset(r, 0, sizeof(*r));
    memcpy(r->saved, saved, stops * sizeof(*saved));
    r->stops = stops;
    ++view_points_phantoms.players;
    return 1;
}

/* The phantom players' ships of this tick. 1: another set or zone than at the last latch; the former set is
 * copied to prev. */
static int view_extra_latch(uint64_t tick, x4_component *prev, uint64_t *prev_ids, unsigned *prev_n) {
    x4_component points[VIEW_EXTRA_MAX], zones[VIEW_EXTRA_MAX];
    uint64_t ids[VIEW_EXTRA_MAX];
    unsigned n = 0;
    for (unsigned k = 0; k < view_points_phantoms.players; k++) {
        view_extra_route_t *r = &view_points_phantoms.routes[k];
        x4_component object = x4_component_none();
        const unsigned stop =
                (unsigned)(((tick + (uint64_t)k * view_points_phantoms.stagger) / view_points_phantoms.hop) %
                           r->stops);
        for (unsigned tries = 0; tries < r->stops && x4_is_null(object); tries++) {
            const unsigned at = (stop + tries) % r->stops;
            object = view_points_phantoms.lookup(r->saved[at], &r->runtime[at]);
        }
        const x4_u64 id = x4_component_runtime_id(object);
        if (x4_is_null(object) || !id.ok) {
            ++view_points_phantoms.gone;
            continue;
        }
        points[n] = object;
        ids[n] = id.value;
        zones[n] = view_zone_of(object);
        ++n;
    }
    int changed = n != view_points_phantom_set.count;
    for (unsigned i = 0; i < n && !changed; i++) {
        changed = !x4_same(points[i], view_points_phantom_set.points[i]) ||
                  !x4_same(zones[i], view_points_phantoms.zone[i]);
    }
    *prev_n = 0;
    if (changed) {
        memcpy(prev, view_points_phantom_set.points, sizeof(view_points_phantom_set.points));
        memcpy(prev_ids, view_points_phantom_set.ids, sizeof(view_points_phantom_set.ids));
        *prev_n = view_points_phantom_set.count;
        ++view_points_phantoms.moves;
    }
    memcpy(view_points_phantom_set.points, points, n * sizeof(*points));
    memcpy(view_points_phantom_set.ids, ids, n * sizeof(*ids));
    memcpy(view_points_phantoms.zone, zones, n * sizeof(*zones));
    view_points_phantom_set.count = n;
    return changed;
}
