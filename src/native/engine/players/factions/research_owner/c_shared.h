/* Research owner, part: what the C tests read of it in both builds: the five library notices' getters and
 * types (the Rust module reads them through imports). */

/* The five notice types about a library, each with the X4 getter that returns it (checked at arming). */
static const struct {
    unsigned getter, type;
} rsch_notices[RSCH_NOTICES] = {{0x9745c0u, 0x164u}, /* U::PlayerResearchAddedEvent (research unlocked) */
                                {0x974020u, 0x175u}, /* production started */
                                {0x974030u, 0x172u}, /* production finished */
                                {0x974060u, 0x171u}, /* production cancelled */
                                {0x9745d0u, 0x151u}}; /* U::PlayerBlueprintAddedEvent */
