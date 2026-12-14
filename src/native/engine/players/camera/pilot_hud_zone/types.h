/* HUD zone, part: X4's message manager and scanners (their numbers, the pins, the vtables) and the types of
 * X4's functions it calls. Included first by the umbrella. */

#define PHZ_MANAGER 0x38f4c38u /* the message manager as its sources read it */
#define PHZ_MANAGER_PLAYER 0x60u
#define PHZ_MAP_HEADER 0x20u /* the manager: its sources' map, the header node */
#define PHZ_MAP_FIRST 0x40u /* the manager: the first node (header +0x20) */
#define PHZ_NODE_PARENT 0x0u
#define PHZ_NODE_LEFT 0x8u
#define PHZ_NODE_RIGHT 0x10u
#define PHZ_NODE_BEGIN 0x28u /* a node: its sources, begin and end */
#define PHZ_NODE_END 0x30u
#define PHZ_SCAN_SLOT 570u /* a source's vtable +0x11d0: re-anchor and rescan */
#define PHZ_SCAN 0xad8dc0u /* UI::ICom::AdjacentZoneScanner's slot 570 */
#define PHZ_STARTED 0x18u /* a scanner: slot 569 ran (its flag) */
#define PHZ_ZONE 0x28u /* a scanner: the zone it holds */
#define PHZ_IS_CLASS 0x11e8u /* a component's vtable: IsOfClass(int) */
#define PHZ_ZONE_CLASS 0x6d
#define PHZ_PARENT 0x70u
#define PHZ_ID 0x8u /* a component: its runtime ID */
#define PHZ_DEPTH 24u
#define PHZ_NODES 512u
#define PHZ_SCANNERS 64u
/* the scanner's changedzone / changedhighwaysection handler: movaps xmm1, xmm2; jmp the rescan */
#define PHZ_EVENT 0xad92e0u
#define PHZ_ZONE_SLOT 114u /* a listener's changedzone (0x57) handler, vtable +0x390 */
#define PHZ_SECTION_SLOT 118u /* a listener's changedhighwaysection (0x4b) handler, vtable +0x3b0 */
/* U::ChangedHighwaySectionEvent's dispatch: jmp [listener's vtable +0x3b0] */
#define PHZ_SECTION_DISPATCH 0x5be230u
#define PHZ_HIGHWAY_CLASS 0x33 /* a highway (U::Highway and every kind of it) */
/* a forced rescan on slot k's highway: at most once per this many scope passes */
#define PHZ_SECTION_PASSES 30u
#define PHZ_DEFER_ZONE 1
#define PHZ_DEFER_SECTION 2
static const struct {
    unsigned rva, size;
    const char *sha;
} phz_pin_table[] = {
        {0xad8dc0u, 0x133u,
         "47b31ca32fab76d84f60e69c0a892ecf9e39d67c34e450534884f901dd338a4e"}, /* slot 570: the listeners, the rescan */
        {0xad8f30u, 0x3aeu,
         "5f63d879e13c6ec737818503f54bbc8bee9862463179a7b878f35dd4c937f4c0"}, /* the rescan: the player's zone, +0x28 */
        {0xad8f00u, 0x26u,
         "a26b6d913dff927c768d742f7e87f9ae5ba3bd2de03a655778725f9c314be787"}, /* slot 569: +0x18, then slot 570 */
        {0xaea500u, 0x151u,
         "9b71ed71191fdc44740aeda13c9378871b317e07fca72bdcccba4fd738a9557d"}, /* the player setter: the map, slot 570 */
        {PHZ_EVENT, 0x8u,
         "a527493190893b85428910e643e40b5843bcf449592fdc8a1b60187e93ad0d2d"}, /* slots 114/118: the rescan */
        {PHZ_SECTION_DISPATCH, 0x13u,
         "16675bd192515f24e18d1fbd435b6dd0f775b4457305df0358c9a29758e6316a"}}; /* the section event to slot 118 */
#define PHZ_PIN_COUNT (sizeof(phz_pin_table) / sizeof(*phz_pin_table))
/* AdjacentZoneScanner, BasicMessageSource, FastObjectSource, PlayerCapShipSource: slot 570 is the scanner's. */
static const uint32_t phz_vtables[] = {0x2beea08u, 0x2bec628u, 0x2be59a0u, 0x2be7d78u};
#define PHZ_VTABLES (sizeof(phz_vtables) / sizeof(*phz_vtables))

typedef unsigned char (*phz_is_class_fn)(void *component, int klass);
typedef void (*phz_scan_fn)(void *source, void *old_player);
typedef void (*phz_zone_fn)(void *listener, void *sender, double time, void *zone, void *old_zone);
typedef void (*phz_section_fn)(void *listener, void *sender, double time);
