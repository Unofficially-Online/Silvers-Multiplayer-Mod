/* Creation trace, part: reads and identity checks of the ship, its controllers and its Agent. */

/* ---- Reads and identity checks ---- */

/* A bounded read of base+offset; 0 on overflow or a fault. */
static int creation_read(uint64_t base, unsigned offset, void *out, size_t size) {
    return base && base <= UINTPTR_MAX - offset && size <= UINTPTR_MAX - (base + offset) &&
           read_local((void *)(uintptr_t)(base + offset), out, size);
}
static void creation_snapshot_once(creation_snapshot *s, const creation_token *token, void *tls) {
    memset(s, 0, sizeof(*s));
    s->thread = GetCurrentThreadId();
    s->ui = s->thread == ui_thread;
    s->main = s->thread == main_thread;
    s->object = token->object;
    s->runtime = token->runtime;
    s->controller = token->controller;
    s->agent = token->agent;
    s->tls = (uintptr_t)tls;
    s->rng_pointer = (uintptr_t)registry_origin_rng(tls);
    unsigned char view = 0;
    if (creation_read(s->tls, 0x300, &s->time, 8)) {
        s->reads |= 1;
    }
    if (creation_read(s->rng_pointer, 0, &s->rng, 8)) {
        s->reads |= 2;
    }
    if (creation_read(s->tls, 0x314, &view, 1)) {
        s->view = view;
        s->reads |= 4;
    }
    if (read_local(X4P(0x38f4ee4), &s->read, 4)) {
        s->reads |= 8;
    }
    if (read_local(X4P(0x2f4b6f4), &s->write, 4)) {
        s->reads |= 16;
    }
    if (s->object) {
        registry_origin_identity_capture(&s->identity, (void *)(uintptr_t)s->object, s->runtime);
    }
    if (s->controller) {
        if (creation_read(s->controller, 0, &s->controller_type, 8)) {
            s->direct_reads |= 1;
        }
        if (s->controller_type == (uintptr_t)(X4P(0x2c51158))) {
            if (creation_read(s->controller, 0x28, &s->controller_owner, 8)) {
                s->direct_reads |= 2;
            }
            if (creation_read(s->controller, 0x30, &s->slots, 8)) {
                s->direct_reads |= 4;
            }
            if (creation_read(s->controller, 0x40, &s->controller_agent, 8)) {
                s->direct_reads |= 8;
            }
            if (creation_read(s->controller, 0xc0, &s->cache_time, 8)) {
                s->direct_reads |= 16;
            }
            if (creation_read(s->controller, 0xc8, &s->cache_index, 4)) {
                s->direct_reads |= 32;
            }
            if (creation_read(s->controller, 0xd0, &s->other_time, 8)) {
                s->direct_reads |= 64;
            }
        }
    }
    /* The token gains an Agent only after its actual constructor returned. */
    if (s->agent) {
        if (creation_read(s->agent, 0xef0, &s->agent_owner, 8)) {
            s->direct_reads |= 128;
        }
        if (s->agent_owner == s->object && s->object) {
            if (creation_read(s->agent, 0xac0, &s->timer, 8)) {
                s->direct_reads |= 256;
            }
            if (creation_read(s->agent, 0xad0, s->navigation, sizeof(s->navigation))) {
                s->direct_reads |= 512;
            }
            if (creation_read(s->agent, 0, s->parameters, sizeof(s->parameters))) {
                s->direct_reads |= 1024;
            }
        }
    }
}
/* Two snapshots that must be equal; the errors found. */
static unsigned creation_snapshot_read(creation_snapshot *s, const creation_token *token, void *tls) {
    creation_snapshot second;
    creation_snapshot_once(s, token, tls);
    creation_snapshot_once(&second, token, tls);
    s->stable = !memcmp(s, &second, sizeof(*s));
    unsigned error = s->reads != 31 || s->view > 1 || s->read > 1 || s->write > 1 ||
                                     s->read + s->write != 1 || !s->stable
                             ? CREATION_E_READ
                             : 0;
    if (s->object && (s->identity.stable != 1 || s->identity.first.object_state != PRESENCE_PRESENT)) {
        error |= CREATION_E_IDENTITY;
    }
    /* A new controller has no vtable yet: its partial reads stay explicit until a completed return. */
    if (s->controller && !(s->direct_reads & 1)) {
        error |= CREATION_E_READ;
    }
    if (s->agent && ((s->direct_reads & 1920) != 1920 || s->agent_owner != s->object)) {
        error |= CREATION_E_IDENTITY;
    }
    return error;
}
static unsigned creation_raw_object(uint64_t object, uint64_t *runtime) {
    uint64_t id = 0, again = 0, type = 0;
    const char *why = NULL;
    if (!object || !creation_read(object, 0, &type, 8) || !creation_read(object, 8, &id, 8) || !id ||
        type != (uintptr_t)(X4P(0x2b99a88)) || world_identity_lookup(id) ||
        !registry_macro_detail((void *)(uintptr_t)object, "ship_arg_xl_builder_01_a_macro", &why) ||
        !creation_read(object, 8, &again, 8) || again != id) {
        return CREATION_E_IDENTITY;
    }
    *runtime = id;
    return 0;
}
static unsigned creation_ref_object(uint64_t ref, uint64_t *object, uint64_t *runtime) {
    uint64_t first = 0, second = 0;
    if (!creation_read(ref, 0, &first, 8) || creation_raw_object(first, runtime) ||
        !creation_read(ref, 0, &second, 8) || first != second) {
        return CREATION_E_IDENTITY;
    }
    *object = first;
    return 0;
}
/* The Static controller: only its exact type and the ship's published pointer are read, no Nav field. */
static int creation_type(uint64_t pointer, unsigned rva) {
    uint64_t a = 0, b = 0;
    return creation_read(pointer, 0, &a, 8) && creation_read(pointer, 0, &b, 8) && a == b &&
           a == (uintptr_t)(X4P(rva));
}
static unsigned creation_selected_identity(const creation_token *t) {
    uint64_t runtime = 0, owner = 0;
    const char *why = NULL;
    return creation_raw_object(t->object, &runtime) || runtime != t->runtime || !t->true_owner ||
                           !creation_read(t->object, 0x348, &owner, 8) || owner != t->true_owner ||
                           !registry_owner_detail((void *)(uintptr_t)t->object, "player", &why)
                   ? CREATION_E_IDENTITY
                   : 0;
}
static int creation_ancillary_caller(unsigned kind, uint64_t caller) {
    int allowed = kind == CREATION_SETTER
                          ? caller == 0x7458c7 || caller == 0x51b71e || caller == 0x6c6e5a ||
                                    caller == 0x746bb8 || caller == 0x6cd8be
                          : kind == CREATION_RANDOM &&
                                    (caller == 0x6bd8fd || caller == 0x14ddd3a || caller == 0x5061ef ||
                                     caller == 0x501440 || caller == 0x4fe58b || caller == 0x50e56e ||
                                     caller == 0x50e6d9 || caller == 0x50ee6c || caller == 0x50f2f2);
    if (!allowed) {
        return 0;
    }
    for (unsigned i = 0; i < sizeof(creation_ancillary_callers) / sizeof(*creation_ancillary_callers); i++) {
        const creation_caller_pin *p = &creation_ancillary_callers[i];
        if (caller == p->caller) {
            return !memcmp(X4P(p->site), X4EXPECT(p->site, p->bytes, p->width), p->width);
        }
    }
    return 0;
}
static unsigned creation_aux_read(creation_record *r, unsigned after) {
    uint64_t a = 0, b = 0;
    unsigned error = 0;
    if (r->kind == CREATION_RANDOM) {
        if (creation_read(r->args[0], 0, &a, 8) && creation_read(r->args[0], 0, &b, 8) && a == b) {
            if (after) {
                r->rng_after = a;
            } else {
                r->rng_before = a;
            }
            r->aux_reads |= after ? 8 : 4;
        } else {
            error |= CREATION_E_READ;
        }
    }
    if (r->kind == CREATION_SETTER && r->subject == 1) {
        if (creation_read(r->args[0], 0x200, &a, 8) && creation_read(r->args[0], 0x200, &b, 8) && a == b) {
            if (after) {
                r->published_after = a;
            } else {
                r->published_before = a;
            }
            r->aux_reads |= after ? 2 : 1;
            /* Join this sample to its identity sample before reading it as a Static or Nav change. */
            const registry_presence_sample *identity =
                    after ? &r->after.identity.first : &r->before.identity.first;
            uint64_t expected_type = after ? r->proposed_type : r->stage == 1 ? 0 : 0x2a34b38;
            if (identity->controller != a || identity->controller_type != expected_type) {
                error |= CREATION_E_IDENTITY;
            }
        } else {
            error |= CREATION_E_READ;
        }
        if (!after && creation_read(r->args[1], 0, &a, 8) && creation_read(r->args[1], 0, &b, 8) && a == b) {
            r->proposed_type = registry_local_rva((void *)(uintptr_t)a);
        } else if (!after) {
            error |= CREATION_E_READ;
        }
    }
    return error;
}
static unsigned creation_entry_identity(unsigned kind, const uint64_t *args, creation_token *t) {
    unsigned error = 0;
    uint64_t object = 0, runtime = 0;
    if (kind == CREATION_INITIALIZE || kind == CREATION_PILOT) {
        error = creation_ref_object(args[kind == CREATION_INITIALIZE ? 1 : 2], &object, &runtime);
        if (!error && t->object && (t->object != object || t->runtime != runtime)) {
            error = CREATION_E_IDENTITY;
        }
        if (!error && kind == CREATION_INITIALIZE && !t->object) {
            t->object = object;
            t->runtime = runtime;
        }
        if (kind == CREATION_INITIALIZE && args[2]) {
            error |= CREATION_E_BRANCH; /* Exact null-explicit-owner MD path only. */
        }
        if (kind == CREATION_PILOT && !error) {
            const char *why = NULL;
            uint64_t owner = 0;
            if (!registry_owner_detail((void *)(uintptr_t)object, "player", &why) ||
                !creation_read(object, 0x348, &owner, 8) || !owner ||
                (t->true_owner && t->true_owner != owner)) {
                error |= CREATION_E_IDENTITY;
            } else {
                t->true_owner = owner;
            }
        }
    } else if (kind == CREATION_NAVIGATION) {
        uint64_t published = 0;
        if (t->state != 4 || !t->prior_static || !creation_type(t->prior_static, 0x2a34b38) ||
            !creation_read(t->object, 0x200, &published, 8) || published != t->prior_static ||
            args[1] != t->object || args[2] != t->prior_static || !args[0] || args[0] == t->prior_static ||
            t->controller || creation_selected_identity(t)) {
            error |= CREATION_E_IDENTITY;
        } else {
            t->controller = args[0];
        }
    } else if (kind == CREATION_AGENT) {
        if (t->state != 4 || !t->controller || args[1] != t->object || !args[0] || t->agent ||
            creation_selected_identity(t)) {
            error |= CREATION_E_IDENTITY;
        }
    } else if (kind == CREATION_SETTER) {
        error |= creation_selected_identity(t);
        if (t->state < 4) {
            if (t->prior_static || !creation_type(args[1], 0x2a34b38)) {
                error |= CREATION_E_IDENTITY;
            }
        } else if (!t->controller || args[1] != t->controller || !creation_type(args[1], 0x2c51158)) {
            error |= CREATION_E_IDENTITY;
        }
    } else if (kind == CREATION_EVENT_QUERY || kind == CREATION_POST) {
        if (!t->object || args[0] != t->object) {
            error |= CREATION_E_IDENTITY;
        }
    } else if (kind == CREATION_BUILDER) {
        if (t->state != 4 || !t->builder_order || args[0] != t->handle || args[1] != t->runtime ||
            t->builder_runtime != t->runtime || creation_current || stats.issued != t->execution_tick) {
            error |= CREATION_E_TOKEN;
        }
    }
    return error;
}
