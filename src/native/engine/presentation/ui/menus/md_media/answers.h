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
            const int hidden = e->owner && e->owner != stats.slot;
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
/* The interaction ID of the newest live notification that asks something; 0 none (gate.md_media_question). */
static int mdv_question(void) {
    int best = 0;
    unsigned seq = 0;
    if (!mdv_live()) {
        return 0;
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used) {
            const mdv_t *e = mdv_valid(&mdv[i]);
            const int id = e ? mdv_interaction_id(e) : 0;
            if (id && e->seq > seq) {
                seq = e->seq;
                best = id;
            }
        }
    }
    return best;
}
/* The apply, every client at one tick: the question of notification seq is answered as the UI's call does.
 * 1 the event is raised, 0 the notification or its question is gone, the same everywhere. */
static int mdv_answer(unsigned seq) {
    unsigned char *notes = NULL;
    if (!mdv_live() || !seq || !mdv_fn.raise || !read_local(X4B(mdv_base, MDV_NOTES), &notes, 8) || !notes) {
        return 0;
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        if (mdv[i].used && mdv[i].seq == seq) {
            const mdv_t *e = mdv_valid(&mdv[i]);
            const int id = e ? mdv_interaction_id(e) : 0;
            if (!id) {
                break;
            }
            unsigned char text[32];
            memset(text, 0, sizeof(text)); /* X4 builds its std::string answer here: empty when raised */
            (void)mdv_fn.raise(notes, text, id);
            InterlockedIncrement64(&mdv_answers);
            return 1;
        }
    }
    InterlockedIncrement64(&mdv_answers_gone);
    return 0;
}
