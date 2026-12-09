/* Pilot join modules: the per-slot modules' state at the join save T, carried to the joiner.
 * The saver packs each slot's death record, leased guns, UI replay queues and staged sections, staged hit
 * claims, posts and pending starts; the joiner checks them before R1 and applies them after R4.
 * Turn on: with pilot_join (native_gate_join_in_window, set in games with open slots).
 * Limits: a slot dead or in its suit, missiles in flight or a gun the simulation holds refuse it (stop 91).
 * History: docs/native/history/pilot_join.md */

/* How it works.
 * The package's entries after R3/R4's: m5 (one record of every slot's module state), dh (slot 1's held keys),
 * urK_I (the UI replay's staged sections due after T), hrI (the hit claims staged for after T) and hc (the
 * consumed projectile keys). The joiner binds each leased gun to its own object by runtime ID, takes the
 * session's ID for a slot ship built after the load, and takes every slot's post and start as pending.
 * Included after presentation/ui/replay/ui_replay.h, for the UI replay's types. */

/* Entry points (all called by players/slots/pilot_join.h).
 *   pjoin_m5_put(out, capacity, n, t)          the saver in frame T: its entries after R3/R4's
 *   pjoin_m5_reset()                           the joiner, before it parses the package
 *   pjoin_m5_get(name, length, value, chars)   the joiner's parse, per entry: 1 taken, 0 refused, -1 not R5's
 *   pjoin_m5_complete(t)                       the joiner: every needed entry seen and consistent
 *   pjoin_m5_check()                           the joiner before R1: every refusal; guns bound to its objects
 *   pjoin_m5_adopt_ships()                     the joiner after the checks: slot ships built after the load
 *   pjoin_m5_apply()                           the joiner after R4: the checked state in
 *   pjoin_m5_foot_state()                      pilot_join, tests: slot 1's foot state at T, as carried */

/* Switches: none of its own; it runs with pilot_join's join inside the window (native_gate_join_in_window).
 * Stop: the pilot stop 91 (stage join_resume); the why is pjoin_resume_why (status join_resume=):
 *   state_m5, state_ui, state_hit, state_missing   the package's entries
 *   m5_version, modules_armed, death_at_T, slot_ship_missing, missiles_at_T, foot_at_T, post_name,
 *   post_unknown, start_kind, fire_count, fire_foreign, fire_gun, fire_controller, hit_ring   the checks
 *   slot_ship_unresolved                           the adoption of a slot ship */

/* ---- The m5 record ---- */
#define PJOIN_M5_VERSION 3u /* 3 (6 Dec 2026): what a continued session's slots still start at (pstart) */
typedef struct {
    uint32_t leased, count, empty;
    int32_t group;
    uint64_t runtime[PFIRE_GUNS];
    unsigned char flag[PFIRE_GUNS], foreign[PFIRE_GUNS];
} pjoin_fire_tx;
typedef struct {
    /* armed: 1 death, 2 fire, 4 foot, 8 foot slots, 16 UI replay, 32 native hit claims, 128 room attention */
    uint32_t version, armed;
    uint32_t death_delay, death_suit, death_dead, death_released, death_retired;
    uint32_t missiles, foot_state, walking;
    uint64_t runtime[PILOT_SLOTS];
    pdeath_slot death[PILOT_SLOTS];
    pjoin_fire_tx fire[PILOT_SLOTS];
    uint32_t q_count, q_applied[PILOT_SLOTS];
    uirep_q_alias q[UIREP_Q_ALIASES];
    /* [k-1]: slot k's start place still pending (an absent slot's; players/slots/pilot_start.h) */
    pstart_slot start[PILOT_SLOTS];
    /* [k-1]: slot k's post by name ('' none; slot 1's: foot_state) */
    char post[PILOT_SLOTS][PSLOT_POST_NAME_MAX + 1];
} pjoin_m5;

/* ---- The joiner's received state ---- */

/* The record travels as its bytes in hex: its layout is part of the wire between two clients of one build. */
static pjoin_m5 pjoin_m5_rx; /* m5 */
static unsigned char pjoin_dh_rx[2][512]; /* dh: slot 1's held keys (pdeath_held) */
static int pjoin_m5_seen, pjoin_dh_seen;
static uint32_t pjoin_m5_foot_state(void) {
    return pjoin_m5_seen ? pjoin_m5_rx.foot_state : PFOOT_SEATED;
}
static uirep_staged pjoin_ui_ring[PILOT_SLOTS][UIREP_RING]; /* urK_I */
/* hrI: the hit claims staged for a tick after T, by ring index; hc: the consumed projectile keys. */
static uint64_t pjoin_hit_tick[HIT_RING];
static unsigned pjoin_hit_count[HIT_RING];
static hit_staged pjoin_hit_ring[HIT_RING][HIT_STAGED_MAX];
static uint64_t pjoin_hit_consumed[HIT_CONSUMED_CAP];
static unsigned pjoin_hit_consumed_count;
static int pjoin_m5_refuse(const char *why) {
    pjoin_resume_why = why;
    return 0;
}
static unsigned pjoin_ship_adopt; /* bit i: slot i+1's ship on the session is not the one resolved here */
/* pjoin_ships_adopted (status adopted_ships=) is players/slots/pilot_join.h's (session.h). */

/* ---- The saver ---- */

static unsigned pjoin_m5_armed(void) {
    return (pdeath_armed ? 1u : 0u) | (pfire_armed ? 2u : 0u) | (pfoot_armed ? 4u : 0u) |
           (pfslot_armed ? 8u : 0u) | (uirep_armed ? 16u : 0u) | (hitn_armed ? 32u : 0u) |
           (prat_on ? 128u : 0u);
}
static void pjoin_m5_pack(pjoin_m5 *m) {
    memset(m, 0, sizeof(*m));
    m->version = PJOIN_M5_VERSION;
    m->armed = pjoin_m5_armed();
    m->death_delay = pdeath_delay;
    m->death_suit = (uint32_t)pdeath_suit;
    m->death_dead = pdeath_dead;
    m->death_released = pdeath_released;
    m->death_retired = pdeath_retired;
    m->foot_state = pfoot_armed ? pfoot_state : PFOOT_SEATED;
    for (unsigned k = 2; pfslot_armed && k <= PILOT_SLOTS; k++) {
        if (pfslots[k].walking) {
            m->walking |= 1u << (k - 1);
        }
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].aboard) {
            m->walking |= 1u << (k - 1); /* at a post of another ship: not carried yet (foot_at_T) */
        }
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].seated) {
            if (pslots[k].at_post &&
                !pslot_post_name(pslots[k].at_post, m->post[k - 1], sizeof(m->post[k - 1]))) {
                m->post[k - 1][0] = 0;
            }
        } else {
            memcpy(m->post[k - 1], pslot_start_post[k], sizeof(m->post[k - 1]));
        }
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        m->start[k - 1].kind = pstart[k].kind;
        m->start[k - 1].id = pstart[k].id;
        memcpy(m->start[k - 1].place, pstart[k].place, sizeof(pstart[k].place));
        memcpy(m->start[k - 1].post, pstart[k].post, sizeof(pstart[k].post));
    }
    for (unsigned i = 0; i < PILOT_SLOTS; i++) {
        m->runtime[i] = pilot_slots[i].runtime;
        memcpy(&m->death[i], &pdeath_slots[i], sizeof(pdeath_slot));
        if (pfire_missiles[i].shooting) {
            m->missiles |= 1u << i;
        }
        const pfire_slot *f = &pfire_slots[i];
        pjoin_fire_tx *x = &m->fire[i];
        x->leased = f->leased;
        x->count = f->count;
        x->empty = f->empty;
        x->group = f->group;
        for (unsigned g = 0; g < f->count && g < PFIRE_GUNS; g++) {
            x->runtime[g] = f->guns[g].runtime;
            x->flag[g] = f->guns[g].flag;
            x->foreign[g] = f->guns[g].foreign;
        }
    }
    m->q_count = uirep_q_alias_count;
    memcpy(m->q_applied, uirep_q_applied, sizeof(m->q_applied));
    memcpy(m->q, uirep_q_aliases, sizeof(m->q));
}
/* The saver: the entries after R3/R4's (players/slots/pilot_join.h pjoin_tables_state); the new length, -1
 * when it does not fit. */
static int pjoin_m5_put(char *out, size_t capacity, int n, uint64_t t) {
    static pjoin_m5 m;
    static unsigned char hit[16 + HIT_STAGED_MAX * sizeof(hit_staged)];
    pjoin_m5_pack(&m);
    n += snprintf(out + n, capacity - (size_t)n, "|m5=");
    if (n <= 0 || (size_t)n >= capacity ||
        (n = pjoin_hex_put(out, capacity, n, (const unsigned char *)&m, sizeof(m))) < 0) {
        return -1;
    }
    n += snprintf(out + n, capacity - (size_t)n, "|dh=");
    if (n <= 0 || (size_t)n >= capacity ||
        (n = pjoin_hex_put(out, capacity, n, &pdeath_held[0][0], sizeof(pdeath_held))) < 0) {
        return -1;
    }
    for (unsigned k = 0; k < PILOT_SLOTS; k++) {
        for (unsigned i = 0; i < UIREP_RING; i++) {
            const uirep_staged *e = &uirep_ring[k][i];
            if (!e->present || e->tick <= t) {
                continue;
            }
            n += snprintf(out + n, capacity - (size_t)n, "|ur%u_%u=", k, i);
            if (n <= 0 || (size_t)n >= capacity ||
                (n = pjoin_hex_raw(out, capacity, n, (const unsigned char *)e, sizeof(*e))) < 0) {
                return -1;
            }
        }
    }
    for (unsigned i = 0; i < HIT_RING; i++) {
        const unsigned count = hit_stage_count[i];
        if (hit_stage_tick[i] <= t || !count || count > HIT_STAGED_MAX) {
            continue;
        }
        memset(hit, 0, sizeof(hit));
        memcpy(hit, &hit_stage_tick[i], 8);
        memcpy(hit + 8, &count, 4);
        memcpy(hit + 16, hit_stage_ring[i], count * sizeof(hit_staged));
        n += snprintf(out + n, capacity - (size_t)n, "|hr%u=", i);
        if (n <= 0 || (size_t)n >= capacity ||
            (n = pjoin_hex_raw(out, capacity, n, hit, 16 + count * sizeof(hit_staged))) < 0) {
            return -1;
        }
    }
    if (hit_consumed_count && hit_consumed_count <= HIT_CONSUMED_CAP) {
        n += snprintf(out + n, capacity - (size_t)n, "|hc=");
        if (n <= 0 || (size_t)n >= capacity ||
            (n = pjoin_hex_raw(out, capacity, n, (const unsigned char *)hit_consumed,
                               hit_consumed_count * 8u)) < 0) {
            return -1;
        }
    }
    return n > 0 && (size_t)n < capacity ? n : -1;
}

/* ---- The joiner's parse ---- */

static void pjoin_m5_reset(void) {
    memset(&pjoin_m5_rx, 0, sizeof(pjoin_m5_rx));
    memset(pjoin_dh_rx, 0, sizeof(pjoin_dh_rx));
    pjoin_m5_seen = pjoin_dh_seen = 0;
    memset(pjoin_ui_ring, 0, sizeof(pjoin_ui_ring));
    memset(pjoin_hit_tick, 0, sizeof(pjoin_hit_tick));
    memset(pjoin_hit_count, 0, sizeof(pjoin_hit_count));
    pjoin_hit_consumed_count = 0;
}
/* The joiner's parse, one entry: 1 taken, 0 refused (pjoin_resume_why), -1 not an R5 name. */
static int pjoin_m5_get(const char *name, size_t length, const char *value, size_t chars) {
    unsigned k = 0, i = 0;
    int used = 0;
    if (length == 2 && !memcmp(name, "m5", 2)) {
        if (pjoin_m5_seen ||
            !pjoin_hex_get(value, chars, (unsigned char *)&pjoin_m5_rx, sizeof(pjoin_m5_rx))) {
            return pjoin_m5_refuse("state_m5");
        }
        pjoin_m5_seen = 1;
        return 1;
    }
    if (length == 2 && !memcmp(name, "dh", 2)) {
        if (pjoin_dh_seen || !pjoin_hex_get(value, chars, &pjoin_dh_rx[0][0], sizeof(pjoin_dh_rx))) {
            return pjoin_m5_refuse("state_m5");
        }
        pjoin_dh_seen = 1;
        return 1;
    }
    if (length == 2 && !memcmp(name, "hc", 2)) {
        if (pjoin_hit_consumed_count || !chars || chars % 16 || chars / 16 > HIT_CONSUMED_CAP ||
            !pjoin_hex_get(value, chars, (unsigned char *)pjoin_hit_consumed, chars / 2)) {
            return pjoin_m5_refuse("state_hit");
        }
        pjoin_hit_consumed_count = (unsigned)(chars / 16);
        return 1;
    }
    if (length > 2 && name[0] == 'u' && name[1] == 'r') {
        if (sscanf(name, "ur%u_%u%n", &k, &i, &used) != 2 || (size_t)used != length || k >= PILOT_SLOTS ||
            i >= UIREP_RING || pjoin_ui_ring[k][i].present ||
            !pjoin_hex_get(value, chars, (unsigned char *)&pjoin_ui_ring[k][i], sizeof(uirep_staged)) ||
            !pjoin_ui_ring[k][i].present || pjoin_ui_ring[k][i].length > UIREP_SECTION_MAX) {
            return pjoin_m5_refuse("state_ui");
        }
        return 1;
    }
    if (length > 2 && name[0] == 'h' && name[1] == 'r') {
        static unsigned char hit[16 + HIT_STAGED_MAX * sizeof(hit_staged)];
        unsigned count = 0;
        if (sscanf(name, "hr%u%n", &i, &used) != 1 || (size_t)used != length || i >= HIT_RING ||
            pjoin_hit_count[i] || chars < 32 || chars % 2 || chars / 2 > sizeof(hit) ||
            !pjoin_hex_get(value, chars, hit, chars / 2)) {
            return pjoin_m5_refuse("state_hit");
        }
        memcpy(&pjoin_hit_tick[i], hit, 8);
        memcpy(&count, hit + 8, 4);
        if (!count || count > HIT_STAGED_MAX || chars / 2 != 16 + count * sizeof(hit_staged) ||
            pjoin_hit_tick[i] % HIT_RING != i) {
            return pjoin_m5_refuse("state_hit");
        }
        memcpy(pjoin_hit_ring[i], hit + 16, count * sizeof(hit_staged));
        pjoin_hit_count[i] = count;
        return 1;
    }
    return -1;
}
static int pjoin_m5_complete(uint64_t t) {
    if (!pjoin_m5_seen || !pjoin_dh_seen) {
        return pjoin_m5_refuse("state_missing");
    }
    for (unsigned k = 0; k < PILOT_SLOTS; k++) {
        for (unsigned i = 0; i < UIREP_RING; i++) {
            if (pjoin_ui_ring[k][i].present &&
                (pjoin_ui_ring[k][i].tick <= t || pjoin_ui_ring[k][i].tick % UIREP_RING != i)) {
                return pjoin_m5_refuse("state_ui");
            }
        }
    }
    for (unsigned i = 0; i < HIT_RING; i++) {
        if (pjoin_hit_count[i] && pjoin_hit_tick[i] <= t) {
            return pjoin_m5_refuse("state_hit");
        }
    }
    return 1;
}

/* ---- The joiner's checks and the ships it adopts ---- */

/* The joiner, before R1 (nothing has changed when one refuses): every check, and the guns bound to this
 * client's objects. */
static pfire_slot pjoin_fire_rx[PILOT_SLOTS];
static int pjoin_m5_check(void) {
    const pjoin_m5 *m = &pjoin_m5_rx;
    if (m->version != PJOIN_M5_VERSION) {
        return pjoin_m5_refuse("m5_version");
    }
    if (m->armed != pjoin_m5_armed() ||
        (pdeath_armed && (m->death_delay != pdeath_delay || (int)m->death_suit != pdeath_suit))) {
        return pjoin_m5_refuse("modules_armed");
    }
    if (m->death_dead) {
        return pjoin_m5_refuse("death_at_T");
    }
    for (unsigned i = 0; i < PILOT_SLOTS; i++) {
        const pdeath_slot *d = &m->death[i];
        if (d->state != PDEATH_ALIVE || d->lost || d->in_suit || d->suit_tick) {
            return pjoin_m5_refuse("death_at_T");
        }
    }
    pjoin_ship_adopt = 0;
    /* a ship built after the load: the session's ID must be a live object here */
    for (unsigned i = 0; i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        unsigned char *object = NULL;
        uint64_t id = 0;
        if (m->runtime[i] == pilot_slots[i].runtime) {
            continue;
        }
        if (!m->runtime[i] || !pdeath_find || !(object = pdeath_find(pdeath_map, m->runtime[i], 4)) ||
            !read_local(object + 8, &id, 8) || id != m->runtime[i]) {
            return pjoin_m5_refuse("slot_ship_missing");
        }
        pjoin_ship_adopt |= 1u << i;
    }
    if (m->missiles) {
        return pjoin_m5_refuse("missiles_at_T");
    }
    if ((m->foot_state != PFOOT_SEATED && m->foot_state != PFOOT_POST && m->foot_state != PFOOT_WALKING) ||
        m->walking) {
        return pjoin_m5_refuse("foot_at_T");
    }
    /* each slot's post by name: a lower-case word that ends inside its field */
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        const char *name = m->post[k - 1];
        size_t n = 0;
        while (n < sizeof(m->post[k - 1]) && name[n]) {
            if (!((name[n] >= 'a' && name[n] <= 'z') || (name[n] >= '0' && name[n] <= '9') ||
                  name[n] == '_')) {
                return pjoin_m5_refuse("post_name");
            }
            n++;
        }
        if (n >= sizeof(m->post[k - 1]) || (n && !(name[0] >= 'a' && name[0] <= 'z'))) {
            return pjoin_m5_refuse("post_name");
        }
        if (n && !pslot_post_index(name)) {
            return pjoin_m5_refuse("post_unknown");
        }
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (m->start[k - 1].kind > PSTART_SUIT || m->start[k - 1].post[PSLOT_POST_NAME_MAX]) {
            return pjoin_m5_refuse("start_kind");
        }
    }
    memset(pjoin_fire_rx, 0, sizeof(pjoin_fire_rx));
    for (unsigned i = 0; pfire_armed && i < PILOT_SLOTS; i++) {
        const pjoin_fire_tx *x = &m->fire[i];
        pfire_slot *f = &pjoin_fire_rx[i];
        if (x->count > PFIRE_GUNS || (x->count && !x->leased)) {
            return pjoin_m5_refuse("fire_count");
        }
        f->leased = x->leased;
        f->count = x->count;
        f->empty = x->empty;
        f->group = x->group;
        for (unsigned g = 0; g < x->count; g++) {
            unsigned char *gun = (unsigned char *)pfire_find(x->runtime[g]), *controller = NULL;
            if (x->foreign[g]) {
                return pjoin_m5_refuse("fire_foreign");
            }
            if (!gun || !read_local(gun + PFIRE_CONTROLLER, &controller, 8)) {
                return pjoin_m5_refuse("fire_gun");
            }
            if (!pfire_is(controller, PFIRE_MINDLESS_VTABLE)) {
                return pjoin_m5_refuse("fire_controller");
            }
            f->guns[g].object = gun;
            f->guns[g].controller = controller;
            f->guns[g].runtime = x->runtime[g];
            f->guns[g].flag = x->flag[g];
        }
    }
    for (unsigned i = 0; i < HIT_RING; i++) {
        if (pjoin_hit_count[i] && hit_stage_tick[i] == pjoin_hit_tick[i] &&
            pjoin_hit_count[i] + hit_stage_count[i] > HIT_STAGED_MAX) {
            return pjoin_m5_refuse("hit_ring");
        }
    }
    /* every slot's post as the session has it at T: the pending first seats here (R1, the handover seats) */
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        memcpy(pslot_start_post[k], m->post[k - 1], sizeof(pslot_start_post[k]));
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        pstart[k] = m->start[k - 1];
    }
    return 1;
}
/* The joiner, after the checks and before R1: each slot whose ship is not the window's takes the session's
 * runtime ID for it and resolves it (the joiner's objects sit at the session's IDs, native_gate_join_ids). */
static int pjoin_m5_adopt_ships(void) {
    const pjoin_m5 *m = &pjoin_m5_rx;
    for (unsigned i = 0; i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        pilot_slot *s = &pilot_slots[i];
        if (!(pjoin_ship_adopt >> i & 1u)) {
            continue;
        }
        s->runtime = m->runtime[i];
        s->reversed = 1;
        s->renewed = 1;
        s->dead = 0;
        s->seen = 0;
        if (!pilot_resolve(s, pdeath_find, pdeath_map, pdeath_player)) {
            return pjoin_m5_refuse("slot_ship_unresolved");
        }
        ++pjoin_ships_adopted;
    }
    pjoin_ship_adopt = 0;
    return 1;
}

/* ---- The joiner's apply ---- */

/* The joiner, after R4: the checked state in. The hit claims staged after T go first in their apply tick (the
 * session staged them from earlier rows than any the joiner has). */
static void pjoin_m5_apply(void) {
    const pjoin_m5 *m = &pjoin_m5_rx;
    if (pdeath_armed) {
        memcpy(pdeath_slots, m->death, sizeof(pdeath_slots));
        memcpy(pdeath_held, pjoin_dh_rx, sizeof(pdeath_held));
        pdeath_released = m->death_released;
        pdeath_retired = m->death_retired;
    }
    if (pfire_armed) {
        memcpy(pfire_slots, pjoin_fire_rx, sizeof(pfire_slots));
    }
    if (uirep_armed) {
        uirep_q_alias_count = m->q_count;
        memcpy(uirep_q_applied, m->q_applied, sizeof(uirep_q_applied));
        memcpy(uirep_q_aliases, m->q, sizeof(uirep_q_aliases));
        for (unsigned k = 0; k < PILOT_SLOTS; k++) {
            for (unsigned i = 0; i < UIREP_RING; i++) {
                const uirep_staged *e = &pjoin_ui_ring[k][i];
                if (e->present && !(uirep_ring[k][i].present && uirep_ring[k][i].tick == e->tick)) {
                    uirep_ring[k][i] = *e;
                }
            }
        }
    }
    for (unsigned i = 0; i < HIT_RING; i++) {
        if (!pjoin_hit_count[i]) {
            continue;
        }
        static hit_staged merged[HIT_STAGED_MAX];
        unsigned n = pjoin_hit_count[i];
        memcpy(merged, pjoin_hit_ring[i], n * sizeof(hit_staged));
        if (hit_stage_tick[i] == pjoin_hit_tick[i]) {
            memcpy(merged + n, hit_stage_ring[i], hit_stage_count[i] * sizeof(hit_staged));
            n += hit_stage_count[i];
        }
        memcpy(hit_stage_ring[i], merged, n * sizeof(hit_staged));
        hit_stage_tick[i] = pjoin_hit_tick[i];
        hit_stage_count[i] = n;
    }
    if (pjoin_hit_consumed_count) {
        memcpy(hit_consumed, pjoin_hit_consumed, pjoin_hit_consumed_count * 8u);
        hit_consumed_count = pjoin_hit_consumed_count;
    }
}
