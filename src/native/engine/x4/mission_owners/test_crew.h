/* Map two IDs to synthetic ship and room components for the AI frame walk. */
static struct {
    unsigned char *ship, *room;
} test_cmd;
static unsigned char *test_mpp_cmd_component(uint64_t id) {
    return id == 0x9001 ? test_cmd.ship : id == 0x9003 ? test_cmd.room : NULL;
}
static int test_mpp_cmd_ship(const unsigned char *component) {
    return component && component != test_cmd.room;
}
