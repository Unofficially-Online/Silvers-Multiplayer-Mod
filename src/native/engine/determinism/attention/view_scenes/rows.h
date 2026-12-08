/* View scenes, part: rows of X4's answers in a slot's scope (diagnostic). */

/* ---- Rows of X4's answers in a slot's scope (diagnostic) ---- */

#define VSC_ASK_ROWS 24u
#define VSC_ASK_FRAMES 12u
typedef struct {
    uint64_t tick, zone, sector, own;
    unsigned scope, home, frames;
    const char *native;
    char cue[56];
    uint32_t rva[VSC_ASK_FRAMES];
} vsc_ask;
static vsc_ask vsc_asks[VSC_ASK_ROWS];
static unsigned vsc_ask_count, vsc_ask_read; /* rows noted, rows read (the probe) */
static uint64_t vsc_id_of(const void *object) {
    uint64_t id = 0;
    return object && read_local((const unsigned char *)object + 8, &id, 8) ? id : 0;
}
/* A diagnostic, reads only: the first ask of each kind, slot, sector and cue, then nothing. Frame thread (a
 * slot's scope). */
static void vsc_ask_note(void *zone, void *sector, void *scene, unsigned home) {
    const char *const cue =
            script_rng_current && script_rng_current->id.name[0] ? script_rng_current->id.name : "-";
    const uint64_t id = vsc_id_of(sector);
    for (unsigned i = 0; i < vsc_ask_count; i++) {
        if (vsc_asks[i].scope == pstk_scope_slot && vsc_asks[i].home == home && vsc_asks[i].sector == id &&
            !strncmp(vsc_asks[i].cue, cue, sizeof(vsc_asks[i].cue) - 1)) {
            return;
        }
    }
    if (vsc_ask_count >= VSC_ASK_ROWS) {
        return;
    }
    vsc_ask *const r = &vsc_asks[vsc_ask_count];
    memset(r, 0, sizeof(*r));
    r->tick = stats.issued;
    r->scope = pstk_scope_slot;
    r->home = home;
    r->zone = vsc_id_of(zone);
    r->sector = id;
    r->native = !scene ? "none" : scene == vsc_a.scene ? "A" : scene == vsc_entries[0].scene ? "B" : "other";
    unsigned char *const player = pstk_scope_slot <= PILOT_SLOTS ? pslots[pstk_scope_slot].player : NULL;
    r->own = player ? vsc_id_of(rc_ancestor(player, 0x58)) : 0;
    snprintf(r->cue, sizeof(r->cue), "%s", cue);
    void *at[40];
    const USHORT got = image ? unwind_capture(0, 40, at, NULL) : 0;
    for (unsigned i = 0; i < got && r->frames < VSC_ASK_FRAMES; i++) {
        if ((unsigned char *)at[i] >= image && (unsigned char *)at[i] < X4P(0x1bc0000u)) {
            r->rva[r->frames++] = (uint32_t)(X4R((uintptr_t)at[i]));
        }
    }
    MemoryBarrier();
    ++vsc_ask_count;
}
/* The rows not read yet as lines, for gate.mpp_notice_rows. */
static int vsc_ask_text(char *out, size_t capacity) {
    size_t n = 0;
    out[0] = 0;
    while (vsc_ask_read < vsc_ask_count && n + 360 < capacity) {
        const vsc_ask *const r = &vsc_asks[vsc_ask_read++];
        status_row row = status_begin(out + n, capacity - n);
        status_word(&row, "VIEW_SCENE_ASK");
        status_u64(&row, "tick", r->tick);
        status_uint(&row, "slot", r->scope);
        status_text(&row, "kind", r->home ? "home" : "other");
        status_text(&row, "x4", r->native);
        status_hex_u64(&row, "zone", r->zone);
        status_hex_u64(&row, "sector", r->sector);
        status_hex_u64(&row, "own_sector", r->own);
        status_text(&row, "cue", r->cue);
        status_key(&row, "chain");
        for (unsigned i = 0; i < r->frames; i++) {
            if (i) {
                status_append_text(&row, ",");
            }
            status_append_hex(&row, r->rva[i]);
        }
        status_append_text(&row, r->frames ? "" : "-");
        status_append_text(&row, "\n");
        n += (size_t)status_length(&row);
    }
    return (int)n;
}
