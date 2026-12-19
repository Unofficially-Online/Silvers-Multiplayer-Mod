/* MD media, part: what the UI's four functions answer here, and the answer to a notification's
 * question. */

/* ---- What the UI's four functions answer ---- */

/* core/gate.c's hooks mdv_lua_* call these behind the Lua ABI. */
/* StartCutscene(descriptor): the running cutscene's ID; 0 one of ours that runs no more, so nothing starts;
 * -1 not ours. */
static int mdv_ui_cutscene(const unsigned char *desc) {
    if (!mdv_live() || !desc) {
        return -1;
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used && mdv[i].desc == desc) {
            const mdv_t *e = mdv_valid(&mdv[i]);
            if (!e) {
                return -1;
            }
            const int id = mdv_running(e);
            InterlockedIncrement64(id ? &mdv_ui_starts : &mdv_ui_none);
            return id;
        }
    }
    return -1;
}
/* StopCutscene(ID): 1 when the cutscene is one of ours (the UI stops nothing). */
static int mdv_ui_keep(int cutscene) {
    if (!mdv_live() || !cutscene) {
        return 0;
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used && mdv[i].cutscene == cutscene && mdv_valid(&mdv[i])) {
            InterlockedIncrement64(&mdv_ui_stops);
            return 1;
        }
    }
    return 0;
}
/* A notification's ID: bit 1 it is ours, so ReleaseNotification removes nothing; bit 2 it is another
 * player's, so this client's monitor is not told. release counts the first, else the second. */
static int mdv_ui_note(int id, int release) {
    if (!mdv_live() || !id) {
        return 0;
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used && mdv[i].id == id) {
            const mdv_t *e = mdv_valid(&mdv[i]);
            if (!e) {
                return 0;
            }
            const int hidden = e->show && e->show != stats.slot;
            if (release) {
                InterlockedIncrement64(&mdv_ui_releases);
            } else if (hidden) {
                InterlockedIncrement64(&mdv_ui_hidden);
            }
            return 1 | (hidden ? 2 : 0);
        }
    }
    return 0;
}

/* ---- The answer to a notification's question ---- */

/* An entry's interaction ID on this client, checked against X4's handle table; 0: none. */
static int mdv_interaction_id(const mdv_t *e) {
    unsigned char *interaction = NULL;
    int id = 0;
    if (!read_local(e->note + 0x80, &interaction, 8) || !interaction ||
        !read_local(interaction + 8, &id, 4) || id <= 0 || !mdv_fn.interaction ||
        mdv_fn.interaction(id) != (void *)interaction) {
        return 0;
    }
    return id;
}
/* The sequence number of the live notification whose question has this interaction ID here;
 * 0: not one of ours. */
static unsigned mdv_interaction_seq(int id) {
    if (!mdv_live() || id <= 0) {
        return 0;
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used) {
            const mdv_t *e = mdv_valid(&mdv[i]);
            if (e && mdv_interaction_id(e) == id) {
                return e->seq;
            }
        }
    }
    return 0;
}
/* The chat key is local to the monitor. The scripted probe can still query every live question.
 * Display routing and simulation ownership may differ for world calls. */
static int mdv_question_of(int here, unsigned *owner) {
    int best = 0;
    unsigned seq = 0;
    if (owner) {
        *owner = 0;
    }
    if (!mdv_live()) {
        return 0;
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used) {
            const mdv_t *e = mdv_valid(&mdv[i]);
            const int id = e ? mdv_interaction_id(e) : 0;
            if (id && e->seq > seq && (!here || mdv_shown_here(e->show))) {
                seq = e->seq;
                best = id;
                if (owner) {
                    *owner = e->owner;
                }
            }
        }
    }
    return best;
}
static int mdv_question(void) {
    return mdv_question_of(0, NULL);
}
/* A failed scope leaves the question open. Mark the question before the synchronous raise so
 * the stock handler and the chat key can never answer the same notification twice. */
static int mdv_answer_as(unsigned seq, unsigned slot) {
    unsigned char *notes = NULL;
    if (!mdv_live() || !seq || !mdv_fn.raise || !read_local(X4B(mdv_base, MDV_NOTES), &notes, 8) || !notes) {
        return 0;
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used && mdv[i].seq == seq) {
            mdv_t *e = mdv_valid(&mdv[i]);
            const int id = e ? mdv_interaction_id(e) : 0;
            if (!id || e->answered) {
                break;
            }
            const unsigned k = e->scope >= 2 && e->scope <= PILOT_SLOTS ? e->scope : 0;
            if (k && slot != k) {
                InterlockedIncrement64(&mdv_answers_foreign);
            }
            if (k && !mdv_scope_enter(k)) {
                InterlockedIncrement64(&mdv_answers_refused);
                return -1;
            }
            e->answered = 1;
            unsigned char text[32];
            memset(text, 0, sizeof(text)); /* X4 builds its std::string answer here: empty when raised */
            (void)mdv_fn.raise(notes, text, id);
            if (k) {
                mdv_scope_leave(k);
                InterlockedIncrement64(&mdv_answers_scoped);
            }
            InterlockedIncrement64(&mdv_answers);
            return 1;
        }
    }
    InterlockedIncrement64(&mdv_answers_gone);
    return 0;
}

/* Match the speaker to the caller's offer before raising the interaction. */
#include "x4/md_media/actor.h"
static uint64_t mdv_question_actor(unsigned seq) {
    if (!mdv_live() || !seq) {
        return 0;
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used && mdv[i].seq == seq) {
            const mdv_t *e = mdv_valid(&mdv[i]);
            return e && mdv_interaction_id(e) ? mdv_actor_parameter(e->note) : 0;
        }
    }
    return 0;
}
/* The offer cue's ID when interaction `id` is a mission offer's on this client (the target monitor's
 * click: 'missionoffer interaction' with the offer's cue), checked against X4's handle table; else 0. */
static uint64_t mdv_offer_interaction(int id) {
    return id > 0 && mdv_fn.interaction ? mdv_offer_parameter(mdv_fn.interaction(id), id) : 0;
}
