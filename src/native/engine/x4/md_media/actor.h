/* RaisePlayerInteractionEvent copies the interaction's first script value into the event.
 * Only a component payload identifies an actor. */
static uint64_t mdv_actor_parameter(const unsigned char *note) {
    unsigned char *interaction = NULL, *value = NULL;
    uint32_t type = 0;
    uint64_t id = 0;
    if (!read_local(note + 0x80, &interaction, 8) || !interaction ||
        !read_local(interaction + 0x10, &value, 8) || !value || !read_local(value, &type, 4) ||
        type != MPP_VALUE_COMPONENT || !read_local(value + 8, &id, 8)) {
        return 0;
    }
    return id;
}

/* A mission offer's interaction (the target monitor's click on an offer), its ID at +8 the one asked for:
 * its first value the text 'missionoffer interaction' (a counted string object: the standard string at
 * +0x20 behind the text's hash, its length at +0x30, its room at +0x38), its second (+0x18) a cue value
 * (kind 0x12) with the offer cue's ID; 0 for any other. */
#define MDV_SECOND_PARAMETER 0x18
#define MDV_VALUE_CUE 0x12u
#define MDV_VALUE_TEXT 0x54u
static const char mdv_offer_name[] = "missionoffer interaction";
static uint64_t mdv_offer_parameter(const unsigned char *interaction, int expected) {
    unsigned char *name = NULL, *cue = NULL, *text = NULL, *chars = NULL;
    uint32_t kind = 0;
    uint64_t length = 0, room = 0, id = 0;
    int at = 0;
    char seen[sizeof(mdv_offer_name) - 1];
    if (!interaction || !read_local(interaction + 8, &at, 4) || at != expected ||
        !read_local(interaction + 0x10, &name, 8) || !name ||
        !read_local(interaction + MDV_SECOND_PARAMETER, &cue, 8) || !cue || !read_local(name, &kind, 4) ||
        kind != MDV_VALUE_TEXT || !read_local(name + 8, &text, 8) || !text ||
        !read_local(text + 0x30, &length, 8) || length != sizeof(seen) ||
        !read_local(text + 0x38, &room, 8)) {
        return 0;
    }
    if (room > 15) {
        if (!read_local(text + 0x20, &chars, 8) || !chars) {
            return 0;
        }
    } else {
        chars = text + 0x20;
    }
    if (!read_local(chars, seen, sizeof(seen)) || memcmp(seen, mdv_offer_name, sizeof(seen)) ||
        !read_local(cue, &kind, 4) || kind != MDV_VALUE_CUE || !read_local(cue + 8, &id, 8)) {
        return 0;
    }
    return id;
}
