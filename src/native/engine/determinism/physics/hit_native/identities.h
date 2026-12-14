/* Hit native, part: projectile identities.
 * A projectile's key comes from its shooter's identity and the shooter's ordinal of first casts in the tick.
 * The table is addressed by runtime ID and entries are replaced only by age: the same on every client. */

static hitn_projectile *hitn_lookup(unsigned char *object, uint64_t runtime, int insert, uint64_t tick) {
    unsigned home = (unsigned)lockstep_mix(runtime) & (HITN_TABLE - 1), victim = UINT32_MAX;
    for (unsigned n = 0; n < HITN_PROBES; n++) {
        hitn_projectile *e = &hitn_table[(home + n) & (HITN_TABLE - 1)];
        if (e->object == object && e->runtime == runtime) {
            return e;
        }
        if (!insert) {
            if (!e->object) {
                return NULL;
            }
            continue;
        }
        if (!e->object) {
            victim = (home + n) & (HITN_TABLE - 1);
            break;
        }
        if (victim == UINT32_MAX && e->tick + HITN_EVICT_TICKS < tick) {
            victim = (home + n) & (HITN_TABLE - 1);
        }
    }
    if (!insert || victim == UINT32_MAX) {
        return NULL;
    }
    hitn_projectile *e = &hitn_table[victim];
    memset(e, 0, sizeof(*e));
    e->object = object;
    e->runtime = runtime;
    e->tick = tick;
    return e;
}
static unsigned hitn_next_ordinal(uint64_t shooter, uint64_t tick) {
    if (hitn_ordinal_tick != tick) {
        memset(hitn_ordinals, 0, sizeof(hitn_ordinals));
        hitn_ordinal_tick = tick;
    }
    unsigned home = (unsigned)lockstep_mix(shooter) & (HITN_ORDINALS - 1);
    for (unsigned n = 0; n < HITN_ORDINALS; n++) {
        hitn_ordinal *o = &hitn_ordinals[(home + n) & (HITN_ORDINALS - 1)];
        if (!o->shooter) {
            o->shooter = shooter;
        }
        if (o->shooter == shooter) {
            return o->count++;
        }
    }
    return UINT32_MAX;
}
/* First sight assigns the key; later casts return the same entry. The bullet
 * is the running UpdateFlight's own object, so its header is read directly. */
static hitn_projectile *hitn_identify(unsigned char *bullet, uint64_t tick) {
    uint64_t runtime = *(volatile uint64_t *)(bullet + 8);
    if (!runtime || *(uintptr_t volatile *)bullet != (uintptr_t)(X4P(HITN_BULLET_VTABLE))) {
        return NULL;
    }
    hitn_projectile *e = hitn_lookup(bullet, runtime, 0, tick);
    if (e) {
        return e;
    }
    if (!(e = hitn_lookup(bullet, runtime, 1, tick))) {
        ++hitn_full;
        return NULL;
    }
    unsigned char *shooter = NULL;
    unsigned flags = 0, limit = 0;
    if (!x4_bullet_read_source_weapon_at(bullet, &shooter, 8) || !hitn_bullet_flags(bullet, &flags, &limit)) {
        flags |= HITN_UNMAPPED;
    }
    e->shooter = shooter ? world_identity_portable(hitn_runtime(shooter)) : 0;
    e->shooter_slot = hitn_slot_of(shooter);
    if (!e->shooter) {
        flags |= HITN_UNMAPPED;
    }
    if (!(flags & (HITN_UNMAPPED | HITN_BEAM | HITN_PIERCE))) {
        unsigned ordinal = hitn_next_ordinal(e->shooter, tick);
        if (ordinal != UINT32_MAX) {
            e->ordinal = ordinal;
            e->key = hit_projectile_key(tick, e->shooter, 0, ordinal);
            flags |= HITN_KEYED;
        }
    }
    e->flags = flags;
    if (flags & HITN_KEYED) {
        ++hitn_keyed;
    } else {
        ++hitn_unkeyed;
    }
    return e;
}
static hitn_projectile *hitn_by_key(uint64_t key) {
    if (!key) {
        return NULL;
    }
    for (unsigned i = 0; i < HITN_TABLE; i++) {
        if (hitn_table[i].object && hitn_table[i].key == key) {
            return &hitn_table[i];
        }
    }
    return NULL;
}
