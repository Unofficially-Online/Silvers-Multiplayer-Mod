/* UI missions, part: pins and arming. */

/* ---- Pins and arming ---- */

/* The code that gives the offsets and events above their meaning (9.00), checked at the arming. */
static const struct {
    unsigned rva, size;
    const char *sha;
} uimis_pin_table[] = {
        {0x175860u, 0xc2,
         "9f3fef9a62c837658b1bee8a032e570ca52b301b68b30c4221a4d818f1708568"}, /* AbortMission */
        {0x1b7010u, 0x79,
         "ad75f7152bbf139e70006c2ed3f845a5598ae2d66a2235bab569711fa219a133"}, /* SetActiveMission */
        {0x1b49c0u, 0x128,
         "e0df3565ef3fc190011ff98fd568eaf4844b106679e186e0ab83d05c3bcc03f9"}, /* MissionBriefingInteract... */
        {0x1bbcb0u, 0x285,
         "eb9bba50b5abfd6297e71b4bf5127179d3cd8d6daf2f143d1a20803608b6a928"}, /* StartBriefing */
        {0x1bc9e0u, 0xe0,
         "81d0f07af49dc8630f863298abfd8f81d1eaa587eb8ef378dc86d8898eb2071c"}, /* StopBriefing */
        {0x276b01u, 0x26,
         "7a1c6259cfaed643ea66f7f63e277d2f902438e1fbd7f2cd9639bb8ce5a98e23"}, /* StartConversationFromMenu */
        {0x11784a2u, 0xc0,
         "92bf0ee94059bde52f68ca2b61798bdfc747341e1b5645f912ba72c66dda9374"}, /* conversation state writer */
        {0x12334b0u, 0x41,
         "3aadde51babd0ec1fd7d39aea11d67a94b38fa09f158e5e6537b121faf67a906"}, /* mission manager's creation */
        {0x1224bd1u, 0x7,
         "1b9cdf4b576d06ffe271156bf1a7db4831a7db6030ae6f9c01d2a1f7ae2518f1"}, /* GameClient::Init */
};
static int uimis_pins_checked; /* 0 not yet, 1 held, -1 failed */
/* 1 when every pin holds; the first that fails goes to pin_failed_rva. Checked once. */
static int uimis_pins(void) {
    if (!uimis_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < UIMIS_PIN_COUNT; i++) {
            if (!(ok = hash_ok(X4P(uimis_pin_table[i].rva), uimis_pin_table[i].size,
                               uimis_pin_table[i].sha))) {
                pin_failed_rva = uimis_pin_table[i].rva;
            }
        }
        uimis_pins_checked = ok ? 1 : -1;
    }
    return uimis_pins_checked == 1;
}

/* At the replay's first pass, fail closed: the guard armed with the families' groups, so the calls the
 * capture does not take are refused. */
static int uimis_ready(void) {
    if (!(uirep_families & UIMIS_FAMILIES)) {
        return 1;
    }
    if (!uimis_armed) {
        uimis_why = "ui_missions_not_armed";
        return 0;
    }
    if (!uiguard_armed) {
        uimis_why = "ui_missions_need_guard";
        return 0;
    }
    if (((uirep_families & UIREP_FAMILY_MISSIONS) && !((uiguard_groups >> UIGUARD_G_MISSIONS) & 1u)) ||
        ((uirep_families & UIREP_FAMILY_CONVERSATION) &&
         !((uiguard_groups >> UIGUARD_G_CONVERSATION) & 1u))) {
        uimis_why = "ui_missions_need_guard_group";
        return 0;
    }
    return 1;
}
/* The exports' addresses in the image, unless a test set stand-ins. */
static void uimis_use_image(void) {
    for (unsigned k = 1; k < UIMIS_KINDS; k++) {
        uimis_fn[k] = (uimis_call_fn)(void *)(X4P(uimis_exports[k].rva));
    }
}
/* Checks the pins, the guard and its groups, and claims the entries: 1, or 0 and uimis_why. */
static int uimis_arm(double (*number)(void *, int)) {
    if (!uirep_armed || !(uirep_families & UIMIS_FAMILIES)) {
        uimis_why = "needs_family";
        return 0;
    }
    if (!uimis_pins()) {
        static char pin_why[32];
        snprintf(pin_why, sizeof(pin_why), "pins_ui_missions:%x", pin_failed_rva);
        uimis_why = pin_why;
        return 0;
    }
    uimis_lua_number = number;
    uimis_armed = 1;
    uimis_why = "-";
    if (!uimis_ready() || !uimis_claim_entries()) {
        uimis_armed = 0;
        return 0;
    }
    if (!uimis_fn[UIMIS_ABORT]) {
        uimis_use_image();
    }
    uimis_row_head = uimis_row_tail = 0;
    return 1;
}
