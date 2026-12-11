/* Dock store, kept C part: the nine calls of the rule and the pins of X4's code the rule reads (rvas and
 * bytes), C in both builds; the Rust module reads the call table by its imports. */

/* The nine calls of the rule. pick 1: the two pad searches, which also skip the ship a player flew last. */
static const struct {
    unsigned rva;
    unsigned char pick;
} dks_sites[] = {{X4_RVA_CONTAINER_CAN_PUT_SHIP_INTO_STORAGE_CALL_MAY,
                  0}, /* CanPutShipIntoStorage (the interact menu) */
                 {0x416407u, 1}, /* the search for a pad, every bay of the container */
                 {0x416674u, 1}, /* the search for a pad, the bays of one module */
                 {0x418ca4u, 0}, /* a pad that other ships wait for */
                 {0x7cd805u, 0},
                 {0x7cd8c5u, 0}, /* Ship slot 9 (its state changes) */
                 {X4_RVA_SHIP_SLOT93_CALL_MAY, 0}, /* Ship slot 93 */
                 {0x7d2d43u, 0}, /* the scripts' request_store_ship of one ship */
                 {0x8104e4u, 0}}; /* WalkableModule slot 982 (its bays go) */
#define DKS_SITES (sizeof(dks_sites) / sizeof(*dks_sites))
/* X4's code the rule's reads depend on, compared before arming (dks_pins, c_kept_pins.h). */
static const struct {
    unsigned rva;
    unsigned char size, code[32];
} dks_pins_at[] = {
        {0x418250u, 32, {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x18, 0x56,
                         0x57, 0x41, 0x56, 0x48, 0x83, 0xec, 0x60, 0x45, 0x0f, 0xb6, 0xf1,
                         0x41, 0x0f, 0xb6, 0xe8, 0x48, 0x8b, 0xda, 0x48, 0x8b, 0xf9}}, /* rbx the ship */
        {0x418414u,
         19,
         {0x48, 0x8b, 0x88, 0x98, 0x03, 0x00, 0x00, 0x48, 0x85, 0xc9, 0x74, 0x0d, 0xf6, 0x81, 0xe8, 0x00,
          0x00, 0x00, 0x10}}, /* the area's flag */
        {0x41842du,
         12,
         {0x48, 0x8b, 0x07, 0x48, 0x8b, 0x40, 0x70, 0x48, 0x85, 0xc0, 0x74, 0x19}}, /* the player's parents */
        {0x416433u, 7, {0x48, 0x81, 0xc1, 0x30, 0x6a, 0x00, 0x00}},
        {0x4166a0u, 7, {0x48, 0x81, 0xc1, 0x30, 0x6a, 0x00, 0x00}}}; /* +0x6a30 */
