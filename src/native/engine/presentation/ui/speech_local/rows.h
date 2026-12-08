/* Speech local, part: the ring of SPEECH_* rows and their text for the probe's log. */

/* ---- Rows ---- */

/* A ring of rows, cheap (requests and starts are a few a minute): SPEECH_REQUEST, SPEECH_START, SPEECH_CUT,
 * SPEECH_END and SPEECH_DUR. gate.speech_local_rows() hands the new ones to the probe's log. */
#define SPL_ROWS 64u
#define SPL_CHAIN 6u
static struct {
    uint64_t tick, speaker, first, chosen, start, duration, offset;
    uint32_t line[2], chain[SPL_CHAIN];
    unsigned kind, count, owner, scope, muted, all, same, variant;
    int state[2], result;
    char cue[56];
} spl_rows[SPL_ROWS];
static unsigned spl_rows_written, spl_rows_read;
static int spl_data_state(void *data) {
    int state = -1;
    if (!data || !read_local((unsigned char *)data + 0x10, &state, 4)) {
        state = -1;
    }
    return state;
}
/* A request's row after X4's own request: the speak data's state then and the request's answer. */
static void spl_row_answer(unsigned at, void *data, unsigned char result) {
    at %= SPL_ROWS;
    spl_rows[at].state[1] = spl_data_state(data);
    spl_rows[at].result = result;
}
static unsigned spl_row(unsigned kind, void *data, void *lines, unsigned owner, int muted) {
    uint64_t id = 0;
    uintptr_t span[2] = {0, 0};
    if (!data || !read_local((unsigned char *)data + 8, &id, 8)) {
        id = 0;
    }
    unsigned at = spl_rows_written++ % SPL_ROWS;
    memset(&spl_rows[at], 0, sizeof(spl_rows[at]));
    spl_rows[at].tick = stats.issued;
    spl_rows[at].speaker = id;
    spl_rows[at].kind = kind;
    spl_rows[at].owner = owner;
    spl_rows[at].scope = pstk_scope_slot;
    spl_rows[at].muted = muted < 0 ? 2u : (unsigned)muted;
    spl_rows[at].state[0] = spl_rows[at].state[1] = spl_data_state(data);
    spl_rows[at].result = -1;
    if (lines && read_local(lines, span, sizeof(span)) && span[1] > span[0]) {
        spl_rows[at].count = (unsigned)((span[1] - span[0]) / 0x30);
        if (!read_local((void *)span[0], spl_rows[at].line, 8)) {
            spl_rows[at].line[0] = spl_rows[at].line[1] = 0;
        }
    }
    if (kind == 0 && script_rng_current) {
        snprintf(spl_rows[at].cue, sizeof(spl_rows[at].cue), "%s", script_rng_current->id.name);
    }
    return at;
}
/* A SPEECH_CUT line's fields (spl_cut's row). */
static void spl_cut_text(status_row *row, unsigned at) {
    status_word(row, "SPEECH_CUT");
    status_u64(row, "tick", spl_rows[at].tick);
    status_hex_u64(row, "speaker", spl_rows[at].speaker);
    status_uint(row, "owner", spl_rows[at].owner);
    status_uint(row, "scope", spl_rows[at].scope);
    status_hex_u64(row, "first", spl_rows[at].first);
    status_hex_u64(row, "ended", spl_rows[at].chosen);
    status_uint(row, "candidates", spl_rows[at].all);
    status_key(row, "own");
    status_append_uint(row, spl_rows[at].same);
}
/* A SPEECH_END line's fields (spl_finish's end), or SPEECH_DUR's (a duration changed after the start, the
 * frame's scan). */
static void spl_end_text(status_row *row, unsigned at) {
    if (spl_rows[at].kind == 3) {
        status_word(row, "SPEECH_END");
        status_u64(row, "tick", spl_rows[at].tick);
        status_hex_u64(row, "speaker", spl_rows[at].speaker);
        status_uint(row, "owner", spl_rows[at].owner);
        status_uint(row, "scope", spl_rows[at].scope);
        status_hex_u64(row, "caller", spl_rows[at].first);
        status_int(row, "interrupted", spl_rows[at].result);
        status_int(row, "state", spl_rows[at].state[0]);
        status_key(row, "line");
        status_append_uint(row, spl_rows[at].line[0]);
        status_append_text(row, "/");
        status_append_uint(row, spl_rows[at].count);
        status_hex64(row, "clock", spl_rows[at].chosen);
        status_hex64(row, "start", spl_rows[at].start);
        status_key(row, "duration");
        status_append_hex64(row, spl_rows[at].duration);
    } else {
        status_word(row, "SPEECH_DUR");
        status_u64(row, "tick", spl_rows[at].tick);
        status_hex_u64(row, "speaker", spl_rows[at].speaker);
        status_uint(row, "owner", spl_rows[at].owner);
        status_uint(row, "scope", spl_rows[at].scope);
        status_int(row, "state", spl_rows[at].state[0]);
        status_hex(row, "handle", spl_rows[at].all);
        status_int(row, "ui", spl_rows[at].result);
        status_hex64(row, "old", spl_rows[at].first);
        status_hex64(row, "new", spl_rows[at].chosen);
        status_hex64(row, "start", spl_rows[at].start);
        status_key(row, "clock");
        status_append_hex64(row, spl_rows[at].duration);
    }
}
/* A SPEECH_REQUEST or a SPEECH_START line's fields. */
static void spl_speech_text(status_row *row, unsigned at) {
    if (spl_rows[at].kind == 0) {
        status_word(row, "SPEECH_REQUEST");
        status_u64(row, "tick", spl_rows[at].tick);
        status_hex_u64(row, "speaker", spl_rows[at].speaker);
        status_key(row, "line");
        status_append_uint(row, spl_rows[at].line[0]);
        status_append_text(row, ":");
        status_append_uint(row, spl_rows[at].line[1]);
        status_uint(row, "count", spl_rows[at].count);
        status_uint(row, "owner", spl_rows[at].owner);
        status_uint(row, "scope", spl_rows[at].scope);
        status_key(row, "state");
        status_append_int(row, spl_rows[at].state[0]);
        status_append_text(row, "/");
        status_append_int(row, spl_rows[at].state[1]);
        status_int(row, "result", spl_rows[at].result);
        status_key(row, "cue");
        status_append_text(row, spl_rows[at].cue[0] ? spl_rows[at].cue : "-");
    } else {
        status_word(row, "SPEECH_START");
        status_u64(row, "tick", spl_rows[at].tick);
        status_hex_u64(row, "speaker", spl_rows[at].speaker);
        status_uint(row, "owner", spl_rows[at].owner);
        status_uint(row, "scope", spl_rows[at].scope);
        status_uint(row, "muted", spl_rows[at].muted);
        status_int(row, "state", spl_rows[at].state[0]);
        status_int(row, "after", spl_rows[at].state[1]);
        status_hex64(row, "start", spl_rows[at].start);
        status_hex64(row, "duration", spl_rows[at].duration);
        status_u64(row, "offset", spl_rows[at].offset);
        status_uint(row, "variant", spl_rows[at].variant);
        status_key(row, "handle");
        status_append_hex(row, spl_rows[at].all);
    }
}
/* The rows not handed out yet, one per line; the oldest are lost when more than SPL_ROWS came between two
 * reads. */
static int spl_rows_text(char *out, size_t capacity) {
    size_t n = 0;
    out[0] = 0;
    if (spl_rows_written - spl_rows_read > SPL_ROWS) {
        spl_rows_read = spl_rows_written - SPL_ROWS;
    }
    while (spl_rows_read != spl_rows_written && n + 420 < capacity) {
        const unsigned at = spl_rows_read++ % SPL_ROWS;
        status_row row = status_begin(out + n, capacity - n);
        if (spl_rows[at].kind >= 3) {
            spl_end_text(&row, at);
            if (!status_has_room(&row, 1)) { /* the line with its newline */
                break;
            }
            for (unsigned i = 0; i < SPL_CHAIN;
                 i++) { /* the chain on the same line, each link whole or not */
                const status_mark link = status_mark_here(&row);
                if (i) {
                    status_append_text(&row, "/");
                } else {
                    status_key(&row, "chain");
                }
                status_append_hex(&row, spl_rows[at].chain[i]);
                status_keep_whole(&row, link, 0);
            }
            if (status_has_room(&row, 1)) {
                status_append_text(&row, "\n");
            }
            n += (size_t)status_length(&row);
            continue;
        }
        if (spl_rows[at].kind == 2) {
            spl_cut_text(&row, at);
        } else {
            spl_speech_text(&row, at);
        }
        status_append_text(&row, "\n");
        if (!status_fits(&row)) {
            break;
        }
        n += (size_t)status_length(&row);
    }
    return (int)n;
}
