/* Ship open, part: the tables that stay C while the module is in Rust (tests read them; the Rust reads them
 * through imports): the six ship vtables, the four callers, their call bytes and pins. Included at its old
 * place in ship_open.h and by rust.h. */

static const unsigned sopen_vtables[SOPEN_VTABLES] = {0x2b84a98u, 0x2b7d738u, 0x2b7feb8u,
                                                      0x2b82440u, 0x2b9bff8u, 0x2b99a88u};
static const unsigned sopen_calls_at[4] = {0x3ca630u, 0x3ca6b0u, 0x7dca8cu,
                                           0x7dcaccu}; /* call qword [rax+0x23d8] */
static const unsigned char sopen_call_bytes[6] = {0xff, 0x90, 0xd8, 0x23, 0x00, 0x00};
static const struct {
    unsigned rva, size;
    const char *sha;
} sopen_users[4] = {
        {0x7dca80u, 0x3bu,
         "08668aed4302ec64a71779a85f3adb4402fbae89ae7a73b14051269f44fbf7c1"}, /* U::Ship slot 790 */
        {0x7dcac0u, 0x3bu,
         "e9b98cb8602a246b4ba5943d4e8a098fa18dd1528fa9c27f48a4fdea149cd970"}, /* U::Ship slot 791 */
        {0x3ca5d0u, 0x7du,
         "69aed8ae4d74505cc45fd4f87015b986dbd20596bc08b83597890fed39c2a348"}, /* U::Cockpit slot 790 */
        {0x3ca650u, 0x7du,
         "3255755dbd631a94c715471747c79bb1dc7611d41dda23d74037c11a242c32ff"}}; /* U::Cockpit slot 791 */
