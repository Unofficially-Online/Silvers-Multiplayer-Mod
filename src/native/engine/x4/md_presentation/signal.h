/* The SignalCueAction slot and its protected lookup stay with the other MD vtable hooks in C.
 * SignalCueInstantly runs nested in the sender and needs no carry. */
#define MDP_SIGNAL_VT 0x2c74ee8u
#define MDP_SIGNAL_EXECUTE 0x1123610u
#define MDP_SIGNAL_EXECUTE_SIZE 615u
#define MDP_SIGNAL_EXECUTE_SHA "bde93a061287442fbea87795c10b3f0be68d246372776caeb8c850dd012fc989"
#define MDP_SIGNAL_TARGET 0xcc8920u
#define MDP_SIGNAL_KIND 0x956u

static struct {
    mdp_fn original;
    int installed;
    volatile LONG64 noted, shown;
    unsigned char *(*target_test)(void *action, void *frame);
} mdp_signal;
#define mdp_signal_original mdp_signal.original
#define mdp_signal_installed mdp_signal.installed
#define mdp_signal_noted mdp_signal.noted
#define mdp_signal_shown mdp_signal.shown
#define mdp_signal_target_test mdp_signal.target_test

static unsigned mdp_signal_take(const unsigned char *cue) {
    if (!mdp_signal_count) {
        return 0;
    }
    const uint64_t id = mpp_static_id(cue);
    const unsigned slot = id ? mdp_signal_shift(id, stats.issued) : 0;
    if (slot) {
        InterlockedIncrement64(&mdp_signal_shown);
    }
    return slot;
}

static unsigned char *mdp_signal_target(void *action, void *frame) {
    __try {
        if (mdp_signal_target_test) {
            return mdp_signal_target_test(action, frame);
        }
        typedef unsigned char *(*target_fn)(void *, void *);
        return ((target_fn)(void *)X4P(MDP_SIGNAL_TARGET))((unsigned char *)action + 0x28, frame);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        return NULL;
    }
}

static void mdp_signal_execute(void *action, void *exec, void *frame) {
    if (mdp_armed && stats.active && GetCurrentThreadId() == ui_thread) {
        uint32_t kind = 0;
        const unsigned slot = mpp_show_slot();
        if (slot && read_local((const unsigned char *)action + 8, &kind, 4) && kind == MDP_SIGNAL_KIND) {
            unsigned char *cue = mdp_signal_target(action, frame);
            const uint64_t id = cue ? mpp_static_id(cue) : 0;
            if (id && !mpp_slot_of(cue) && mpp_cue_state(cue) == MPP_STATE_WAITING) {
                mdp_signal_note(id, slot, stats.issued);
                InterlockedIncrement64(&mdp_signal_noted);
            }
        }
    }
    mdp_signal_original(action, exec, frame);
}

static int mdp_signal_swap(void *expected, void *value) {
    void **slot = (void **)(X4P(MDP_SIGNAL_VT) + MDP_SLOT);
    DWORD old, ignored;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((PVOID volatile *)slot, value, expected);
    VirtualProtect(slot, 8, old, &ignored);
    return actual == expected;
}

static int mdp_signal_pins(void) {
    void *now = NULL;
    int32_t rel = 0;
    return read_local(X4P(MDP_SIGNAL_VT) + MDP_SLOT, &now, 8) && now == (void *)X4P(MDP_SIGNAL_EXECUTE) &&
           hash_ok(X4P(MDP_SIGNAL_EXECUTE), MDP_SIGNAL_EXECUTE_SIZE, MDP_SIGNAL_EXECUTE_SHA) &&
           X4P(MDP_SIGNAL_EXECUTE + 0x21u)[0] == 0xe8 &&
           read_local(X4P(MDP_SIGNAL_EXECUTE + 0x22u), &rel, 4) &&
           X4REL(MDP_SIGNAL_EXECUTE + 0x26u, rel) == MDP_SIGNAL_TARGET;
}

/* A mismatch keeps just the signal hook off. All other owner rules have independent pins. */
static void mdp_signal_install(void) {
    mdp_signal_count = 0;
    mdp_signal_noted = mdp_signal_shown = 0;
    if (mdp_signal_installed || !mdp_signal_pins()) {
        return;
    }
    mdp_signal_original = (mdp_fn)X4P(MDP_SIGNAL_EXECUTE);
    if (mdp_signal_swap((void *)mdp_signal_original, (void *)mdp_signal_execute)) {
        mdp_signal_installed = 1;
    }
}

static void mdp_signal_uninstall(void) {
    if (mdp_signal_installed && mdp_signal_swap((void *)mdp_signal_execute, (void *)mdp_signal_original)) {
        mdp_signal_installed = 0;
    }
    mdp_signal_count = 0;
}
