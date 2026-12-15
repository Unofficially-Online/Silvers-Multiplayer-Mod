/* Calls from fleet ships follow the last ordering slot. This table affects presentation only.
 * Joining clients start empty. Object identity is rechecked in case X4 has recycled the ID. */
static struct {
    struct {
        uint64_t id;
        const unsigned char *object;
        unsigned slot;
    } records[MPP_CMD_MAX];
    unsigned next, depth[PILOT_SLOTS + 1];
    volatile LONG64 notes, frames;
} mpp_commands;
#define mpp_cmd_notes mpp_commands.notes
#define mpp_cmd_frames mpp_commands.frames
#define mpp_cmd_show_depth mpp_commands.depth

static void mpp_cmd_reset(void) {
    memset(mpp_commands.records, 0, sizeof(mpp_commands.records));
    mpp_commands.next = 0;
    mpp_cmd_notes = mpp_cmd_frames = 0;
}

static void mpp_cmd_note(unsigned slot, uint64_t runtime) {
    if (!mpp_armed || !slot || slot > PILOT_SLOTS || !runtime) {
        return;
    }
    const unsigned char *object = mpp_cmd_component(runtime);
    if (!object || !mpp_cmd_is_ship(object)) {
        return;
    }
    unsigned at = 0;
    while (at < MPP_CMD_MAX && mpp_commands.records[at].id != runtime) {
        at++;
    }
    if (at == MPP_CMD_MAX) {
        at = mpp_commands.next;
        mpp_commands.next = (at + 1u) % MPP_CMD_MAX;
    }
    mpp_commands.records[at].id = runtime;
    mpp_commands.records[at].object = object;
    mpp_commands.records[at].slot = slot;
    InterlockedIncrement64(&mpp_cmd_notes);
}

static unsigned mpp_present_slot(void) {
    const unsigned k = mpp_show_slot();
    if (k || pstk_scope_slot) {
        return k;
    }
    for (unsigned j = 1; j <= PILOT_SLOTS; j++) {
        if (mpp_cmd_show_depth[j]) {
            return j;
        }
    }
    return 0;
}

static unsigned mpp_cmd_slot_of_object(uintptr_t object) {
    for (unsigned i = 0; object && i < MPP_CMD_MAX; i++) {
        const uint64_t id = mpp_commands.records[i].id;
        if (id && (uintptr_t)mpp_commands.records[i].object == object &&
            mpp_cmd_component(id) == mpp_commands.records[i].object) {
            return mpp_commands.records[i].slot;
        }
    }
    return 0;
}

static void mpp_cmd_show_leave(unsigned code) {
    const unsigned slot = (code >> MPP_FRAME_AI_SHOW_SHIFT) & 15u;
    if (slot && slot <= PILOT_SLOTS && mpp_cmd_show_depth[slot]) {
        --mpp_cmd_show_depth[slot];
    }
}
