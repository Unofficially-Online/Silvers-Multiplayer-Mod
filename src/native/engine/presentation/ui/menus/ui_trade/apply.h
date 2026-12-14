/* UI trade, part: an FFI event's length, its check when received, its subject, and its run on
 * every client at the apply. */

/* ---- Events on the wire and the apply ---- */

/* The bytes an FFI event's arguments take; 0 = not a valid event. */
static unsigned uitrade_length(const unsigned char *data, unsigned n) {
    if (!n || data[0] >= UITRADE_HOOKS) {
        return 0;
    }
    unsigned at = 1;
    const char *spec = uitrade_defs[data[0]].spec;
    for (unsigned i = 0; spec[i]; i++) {
        unsigned need = spec[i] == 'I'                                         ? UIREP_REF
                        : spec[i] == 'b'                                       ? 1
                        : (spec[i] == 'u' || spec[i] == 'i' || spec[i] == 'f') ? 4
                                                                               : 0;
        if (spec[i] == 's' || spec[i] == 'z') {
            if (at >= n) {
                return 0;
            }
            if (spec[i] == 'z' && data[at] == 0xff) {
                need = 1;
            } else if (data[at] > UIREP_STRING_MAX) {
                return 0;
            } else {
                need = 1u + data[at];
            }
        }
        if (need > n - at) {
            return 0;
        }
        at += need;
        if (spec[i] == 'b' && data[at - 1] > 1) {
            return 0;
        }
    }
    return at;
}
/* A section's trade event (presentation/ui/replay/ui_replay.h uirep_event_ok). Any slot: each one's own
 * faction pays. */
static int uitrade_event_ok(unsigned slot, unsigned op, const unsigned char *data, unsigned n,
                            const char **why) {
    (void)slot;
    if (!(uirep_families & UIREP_FAMILY_TRADE)) {
        *why = "ui_trade";
        return 0;
    }
    if (op == UITRADE_OP_LUA) {
        if (n < 2 || !data[0] || data[0] > UITRADE_LUA_GLOBALS) {
            *why = "ui_trade";
            return 0;
        }
        return 1;
    }
    if (uitrade_length(data, n) != n) {
        *why = "ui_trade";
        return 0;
    }
    return 1;
}
/* An FFI event's subject (its first argument): 1 resolved, 0 gone (the same everywhere), -1 the identities
 * differ. */
static int uitrade_subject(const unsigned char *data, unsigned n, uint64_t *runtime) {
    unsigned char *component = NULL;
    if (uitrade_length(data, n) != n) {
        return -1;
    }
    return uirep_resolve(data + 1, runtime, &component);
}
/* One FFI event of this slot, in the probe's frame on every client, after the Lua half's authority check. 1:
 * X4's function ran in the slot's faction scope. 0: nothing ran, the same everywhere (the subject is gone,
 * the slot has no faction). -1: stop (decode, the identities differ, a fault, the scope changed under the
 * call). */
static int uitrade_run(unsigned slot, const unsigned char *data, unsigned n, char *what, size_t capacity) {
    static char strings[UITRADE_ARGS][UIREP_STRING_MAX + 1];
    uint64_t v[UITRADE_ARGS] = {0}, runtime = 0;
    float f = 0.0f;
    if (slot < 1 || slot > PILOT_SLOTS || uitrade_length(data, n) != n) {
        snprintf(what, capacity, "decode");
        return -1;
    }
    const char *spec = uitrade_defs[data[0]].spec, *name = uitrade_defs[data[0]].name;
    unsigned at = 1;
    for (unsigned i = 0; spec[i] && i < UITRADE_ARGS; i++) {
        switch (spec[i]) {
            case 'I': {
                unsigned char *component = NULL;
                int resolved = uirep_resolve(data + at, &runtime, &component);
                at += UIREP_REF;
                if (resolved < 0) {
                    snprintf(what, capacity, "ref_mismatch");
                    return -1;
                }
                if (!resolved) {
                    InterlockedIncrement64(&uitrade_skipped);
                    snprintf(what, capacity, "%s gone", name);
                    return 0;
                }
                v[i] = runtime;
                break;
            }
            case 'u':
            case 'i':
                v[i] = (uint64_t)(int64_t)(int32_t)uitrade_get32(data + at);
                at += 4;
                break;
            case 'b':
                v[i] = data[at++];
                break;
            case 'f': {
                uint32_t bits = uitrade_get32(data + at);
                memcpy(&f, &bits, 4);
                at += 4;
                break;
            }
            case 's':
            case 'z':
                if (spec[i] == 'z' && data[at] == 0xff) {
                    v[i] = 0;
                    at++;
                    break;
                }
                {
                    unsigned len = data[at++];
                    memcpy(strings[i], data + at, len);
                    strings[i][len] = 0;
                    at += len;
                    v[i] = (uint64_t)(uintptr_t)strings[i];
                }
                break;
            default:
                break;
        }
    }
    int scope = uitrade_scope_enter(slot);
    if (scope < 0) {
        InterlockedIncrement64(&uitrade_skipped);
        snprintf(what, capacity, "%s no_faction", name);
        return 0;
    }
    int fault = 0;
    __try {
        uitrade_forward(data[0], v, f);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    int left = uitrade_scope_leave();
    if (fault) {
        snprintf(what, capacity, "fault");
        return -1;
    }
    if (!left) {
        snprintf(what, capacity, "scope");
        return -1;
    }
    InterlockedIncrement64(&uitrade_runs);
    snprintf(what, capacity, "%s%s", name, scope ? " scope" : "");
    return 1;
}
