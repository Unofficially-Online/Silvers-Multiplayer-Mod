/* UI replay, part: the apply of the tick's native events (path_release). */

#ifndef X4MP_RUST_UI_REPLAY /* this part's C; Rust: src/native/rust/engine/presentation/ui/replay */
/* ---- Apply: native events of the tick (path_release) ---- */

static unsigned char *uirep_component(uint64_t runtime) {
    void *map = NULL;
    if (!uirep_fn.find || !read_local(X4B(pnat_base, UIREP_MAP), &map, 8)) {
        return NULL;
    }
    return (unsigned char *)uirep_fn.find(map, runtime, 4);
}
/* 1 = resolved, 0 = gone (the same on every client), -1 = the identities differ: stop. */
static int uirep_resolve(const unsigned char *data, uint64_t *runtime, unsigned char **component) {
    uint32_t check = 0;
    *runtime = uirep_get_ref(data, &check);
    *component = *runtime ? uirep_component(*runtime) : NULL;
    if (!*component) {
        return 0;
    }
    return uirep_check_of(*runtime) == check ? 1 : -1;
}
static int uirep_run_native(unsigned slot, unsigned op, const unsigned char *data, const char **why) {
    uint64_t runtime = 0;
    unsigned char *component = NULL;
    switch (op) {
        case UIREP_OP_ACTIVITY_START:
            if (slot >= 2) {
                uirep_adapter_start(&pslots[slot], data[0]);
            } else {
                uirep_fn.start(NULL, data[0], data[1]);
            }
            break;
        case UIREP_OP_ACTIVITY_STOP:
            if (slot >= 2) {
                uirep_adapter_stop(&pslots[slot], data[0]);
            } else {
                uirep_fn.stop(NULL, data[0], data[1]);
            }
            break;
        case UIREP_OP_TARGET_SET:
        case UIREP_OP_TARGET_CLEAR: {
            int resolved = uirep_resolve(data, &runtime, &component);
            if (resolved < 0) {
                *why = "ui_ref_mismatch";
                return 0;
            }
            if (!resolved) {
                InterlockedIncrement64(&uirep_stale);
                break;
            }
            /* Out of the world counts as gone: when a destroyed component leaves the ID table differs. */
            {
                unsigned char alive = 0;
                if (!read_local(component + 0xd1, &alive, 1) || !alive) {
                    InterlockedIncrement64(&uirep_stale);
                    break;
                }
            }
            /* The stock functions also write the cycling hint: it stays what this client's UI left. */
            uint64_t hint = uirep_get_hint();
            if (op == UIREP_OP_TARGET_SET) {
                unsigned char offset[UIREP_OFFSET];
                memcpy(offset, data + UIREP_REF + 1, UIREP_OFFSET);
                uirep_fn.target_set(component + UIREP_ASSOCIATION, offset, data[UIREP_REF]);
            } else {
                uirep_fn.target_clear(component + UIREP_ASSOCIATION);
            }
            uirep_set_hint(hint);
            break;
        }
        case UIREP_OP_CALL: {
            const uirep_call_spec *c = uirep_spec_of(data[0]);
            uint64_t a[UIREP_ARGS] = {0};
            static __attribute__((aligned(16))) unsigned char vectors[UIREP_ARGS][16];
            static char strings[UIREP_ARGS][UIREP_STRING_MAX + 1];
            unsigned at = 1;
            for (unsigned i = 0; c->spec[i]; i++) {
                switch (c->spec[i]) {
                    case 'P':
                        a[i] = (uint64_t)(uintptr_t)pnat_player();
                        break;
                    case 'C':
                    case 'I': {
                        int resolved = uirep_resolve(data + at, &runtime, &component);
                        at += UIREP_REF;
                        if (resolved < 0) {
                            *why = "ui_ref_mismatch";
                            return 0;
                        }
                        if (!resolved) {
                            InterlockedIncrement64(&uirep_stale);
                            InterlockedIncrement64(&uirep_applied_native);
                            return 1;
                        }
                        a[i] = c->spec[i] == 'C' ? (uint64_t)(uintptr_t)component : runtime;
                        break;
                    }
                    case 'i': { /* 0 as sent; else as 'I' */
                        uint32_t check = 0;
                        if (!uirep_get_ref(data + at, &check) && !check) {
                            at += UIREP_REF;
                            a[i] = 0;
                            break;
                        }
                        int resolved = uirep_resolve(data + at, &runtime, &component);
                        at += UIREP_REF;
                        if (resolved < 0) {
                            *why = "ui_ref_mismatch";
                            return 0;
                        }
                        if (!resolved) {
                            InterlockedIncrement64(&uirep_stale);
                            InterlockedIncrement64(&uirep_applied_native);
                            return 1;
                        }
                        a[i] = runtime;
                        break;
                    }
                    case 'b':
                        a[i] = data[at++];
                        break;
                    case 'w': {
                        uint32_t w = 0;
                        for (unsigned b = 0; b < 4; b++) {
                            w |= (uint32_t)data[at + b] << (8 * b);
                        }
                        at += 4;
                        a[i] = w;
                        break;
                    }
                    case 'V':
                        memcpy(vectors[i], data + at, 16);
                        at += 16;
                        a[i] = (uint64_t)(uintptr_t)vectors[i];
                        break;
                    case 's': {
                        unsigned len = data[at++];
                        memcpy(strings[i], data + at, len);
                        strings[i][len] = 0;
                        at += len;
                        a[i] = (uint64_t)(uintptr_t)strings[i];
                        break;
                    }
                    default:
                        a[i] = 0;
                        break;
                }
            }
            /* Another player's ship as this player's own: refused at capture, skipped here everywhere. */
            if (uirep_call_other_ship(c->spec, data[0], a, slot)) {
                InterlockedIncrement64(&uirep_other_ship_skipped);
                break;
            }
            /* A walking slot's dock request is its way out through the airlock (players/slots/pilot_death.h
             * pvehk_*); a slot in its own spacesuit gets X4's handler, as in the plain game (0 from
             * pvehk_home_key, the tick noted). */
            if (slot >= 2 &&
                (data[0] == UIREP_H_QUICKDOCK || data[0] == UIREP_H_DOCKAT ||
                 data[0] == UIREP_H_DOCKREASON) &&
                pvehk_home_key(slot, 0xafu)) {
                InterlockedIncrement64(&uirep_calls_applied);
                break;
            }
            uirep_forward(data[0], a);
            InterlockedIncrement64(&uirep_calls_applied);
            break;
        }
        case UIPEV_OP:
            if (!uipev_run(slot, data, why)) {
                return 0;
            }
            break;
        case UICS_OP:
            if (!uics_run(slot, data, why)) {
                return 0;
            }
            break;
        default:
            break;
    }
    InterlockedIncrement64(&uirep_applied_native);
    return 1;
}
static int uirep_run_section(unsigned slot, const uirep_staged *e, const char **why) {
    unsigned count = e->bytes[3], at = UIREP_HEAD;
    for (unsigned i = 0; i < count; i++) {
        unsigned op = e->bytes[at], length = e->bytes[at + 1];
        const unsigned char *data = e->bytes + at + 2;
        if (op < UIREP_OP_LUA_FIRST && !uirep_run_native(slot, op, data, why)) {
            return 0;
        }
        at += 2u + length;
    }
    return 1;
}
#endif /* X4MP_RUST_UI_REPLAY */
