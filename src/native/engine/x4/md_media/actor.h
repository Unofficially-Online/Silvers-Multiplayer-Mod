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
