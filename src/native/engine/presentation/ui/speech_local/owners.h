/* Speech local, part: speakers and their owners. The notes, the request's hook and the target
 * readout's option check. */

/* ---- Speakers and requests ---- */

static void spl_speaker_note(uint64_t id, unsigned owner, unsigned kind) {
    unsigned at = SPL_SPEAKERS;
    if (!id || !owner) {
        return;
    }
    for (unsigned i = 0; i < SPL_SPEAKERS; i++) {
        if (spl_speakers[i].id == id) {
            at = i;
            break;
        }
    }
    for (unsigned i = 0; at == SPL_SPEAKERS && i < SPL_SPEAKERS; i++) {
        if (!spl_speakers[i].id) {
            at = i;
        }
    }
    if (at == SPL_SPEAKERS) {
        at = spl_speaker_next;
        spl_speaker_next = (spl_speaker_next + 1u) % SPL_SPEAKERS;
    }
    spl_speakers[at].id = id;
    spl_speakers[at].owner = owner;
    spl_speakers[at].kind = kind;
    InterlockedIncrement64(kind == SPL_KIND_CUE    ? &spl_cues_noted
                           : kind == SPL_KIND_CONV ? &spl_convs_noted
                                                   : &spl_lines_noted);
}
/* A player's conversation: the person it talks to is noted as that player's speaker at the apply of the start
 * (every client, one tick). The note stays until the person is noted again or its row is reused. */
static void spl_conv_note(uint64_t id, unsigned slot) {
    if (!spl_armed || !id || slot < 1 || slot > PILOT_SLOTS) {
        return;
    }
    spl_speaker_note(id, slot, SPL_KIND_CONV);
}
/* A request to speak, before X4's own: whose the speaker's coming lines are. */
static void spl_queue_note(void *data) {
    uint64_t id = 0;
    int state = 0;
    if (!spl_armed || !stats.active || GetCurrentThreadId() != ui_thread || !data ||
        !read_local((unsigned char *)data + 8, &id, 8) || !id) {
        return;
    }
    const unsigned owner = spl_request_slot();
    if (owner) {
        spl_speaker_note(id, owner, SPL_KIND_CUE);
        return;
    }
    for (unsigned i = 0; i < SPL_SPEAKERS; i++) {
        if (spl_speakers[i].id == id && spl_speakers[i].kind == SPL_KIND_CUE) {
            if (read_local((unsigned char *)data + 0x10, &state, 4) && !state) {
                memset(&spl_speakers[i], 0, sizeof(spl_speakers[i]));
                InterlockedIncrement64(&spl_cues_cleared);
            }
            return;
        }
    }
}
/* The owner of a speak data's entity, noted before; 0 for every other one. */
static unsigned spl_speaker_owner(void *data) {
    uint64_t id = 0;
    if (!data || !read_local((unsigned char *)data + 8, &id, 8) || !id) {
        return 0;
    }
    for (unsigned i = 0; i < SPL_SPEAKERS; i++) {
        if (spl_speakers[i].id == id) {
            return spl_speakers[i].owner;
        }
    }
    return 0;
}
/* The request's entry: the note, then X4's own request with every argument as it came. */
__attribute__((noinline)) static unsigned char spl_queue(void *data, void *lines, int priority,
                                                         unsigned char interrupt, void *recipient,
                                                         void *source, unsigned flags, void *text) {
    const spl_queue_fn original = spl_queue_original
                                          ? spl_queue_original
                                          : (spl_queue_fn)(void *)(pslot_page + SPL_QUEUE_TRAMPOLINE);
    const int here = spl_armed && stats.active && GetCurrentThreadId() == ui_thread;
    const unsigned row = here ? spl_row(0, data, lines, spl_request_slot(), -1) : 0u;
    spl_queue_note(data);
    /* whose request this is, for its cut of another line: its speaker's owner as noted, else the scope's slot
     */
    void *const outer_data = spl_request_data;
    const unsigned outer_owner = spl_request_owner;
    if (here) {
        const unsigned noted = spl_speaker_owner(data);
        spl_request_data = data;
        spl_request_owner = noted ? noted : pstk_scope_slot ? pstk_scope_slot : 1u;
    }
    const unsigned char result = original(data, lines, priority, interrupt, recipient, source, flags, text);
    if (here) {
        spl_request_data = outer_data;
        spl_request_owner = outer_owner;
        spl_row_answer(row, data, result);
    }
    return result;
}
static void spl_queue_install(void) {
    DWORD old, ignored;
    if (spl_queue_installed || !pslot_page || !hash_ok(X4P(SPL_QUEUE), SPL_QUEUE_SIZE, SPL_QUEUE_SHA) ||
        memcmp(X4B(pnat_base, SPL_QUEUE), spl_queue_head, 5)) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    pview_abs_jump(pslot_page + SPL_QUEUE_STUB, (void *)spl_queue);
    memcpy(pslot_page + SPL_QUEUE_TRAMPOLINE, spl_queue_head, 5);
    pview_abs_jump(pslot_page + SPL_QUEUE_TRAMPOLINE + 5, X4B(pnat_base, SPL_QUEUE) + 5);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    const int32_t rel =
            (int32_t)((intptr_t)(pslot_page + SPL_QUEUE_STUB) - (intptr_t)(X4B(pnat_base, SPL_QUEUE) + 5));
    spl_queue_patched[0] = 0xe9;
    memcpy(spl_queue_patched + 1, &rel, 4);
    if (pview_cas(SPL_QUEUE, spl_queue_head, spl_queue_patched, 5)) {
        spl_queue_installed = 1;
    }
}
static void spl_queue_restore(void) {
    if (spl_queue_installed && pview_cas(SPL_QUEUE, spl_queue_patched, spl_queue_head, 5)) {
        spl_queue_installed = 0;
    }
}

/* ---- The target readout's option check ---- */

/* X4's check of the speaktargetname option: when it is on, the speaker of the player the routine runs for is
 * noted with that player's slot. */
static unsigned char spl_option(void *config, const char *key, unsigned char fallback) {
    const unsigned char on = (spl_option_original ? spl_option_original
                                                  : (spl_option_fn)(X4P(SPL_OPTION)))(config, key, fallback);
    if (on && spl_armed && stats.active && GetCurrentThreadId() == ui_thread) {
        void *player = spl_player ? spl_player() : (void *)pnat_player(), *entity = NULL;
        uint64_t id = 0;
        __try {
            if (player) {
                (void)(spl_speaker_original ? spl_speaker_original
                                            : (spl_speaker_fn)(X4P(SPL_SPEAKER)))(player, &entity);
            }
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            entity = NULL;
        }
        if (entity && read_local((unsigned char *)entity + 8, &id, 8)) {
            spl_speaker_note(id, pstk_scope_slot ? pstk_scope_slot : 1u, SPL_KIND_READOUT);
        }
    }
    return on;
}
