/* Undock screen, part: X4's sites, the site kinds, the raise's and the handlers' prototypes; it defines no
 * variable and no function. */

/* ---- X4 sites ---- */

#define UDSCR_RAISE 0xb3af30u /* the UI's Lua event raise (events, &name) */
#define UDSCR_RAISE_SIZE 0x40u
#define UDSCR_RAISE_SHA "6249e9c70fc49f4d3880a4a0c54263a3010e2483a7db04ccd7ce2b9c76891824"
#define UDSCR_UNDOCK_PIN 0x72ffdcu /* UndockPlayerShip's core: lea 'playerUndock' ... call 0xb3af30 */
#define UDSCR_UNDOCK_PIN_SIZE 0x33u
#define UDSCR_UNDOCK_PIN_SHA "dcf89666728935c969e2cc2edf3b62e0fb649dcc907cef0adeb54dea70a49ed1"
#define UDSCR_UNDOCK_RET 0x73000fu /* its return address */
#define UDSCR_UNDOCK_NAME 0x2b4b620u
/* the undock's end: the player's ship? lea 'playerUndocked' ... call 0xb3af30 */
#define UDSCR_UNDOCKED_PIN 0x5426a1u
#define UDSCR_UNDOCKED_PIN_SIZE 0x52u
#define UDSCR_UNDOCKED_PIN_SHA "1214d3e2a8ada7ea1d0f31b392b61c12f8a4c183165ddf326fe189d1a78a7e7d"
#define UDSCR_UNDOCKED_RET 0x5426f3u
#define UDSCR_UNDOCKED_NAME 0x2aeca88u
#define UDSCR_GETUP_PIN 0x717126u /* the stand-up: lea 'playerGetUp' ... call 0xb3af30 */
#define UDSCR_GETUP_PIN_SIZE 0x33u
#define UDSCR_GETUP_PIN_SHA "f6bbe4796e3e2fd0fa64ce7026482509a0666dac4630ba246f732f0d16ecdc19"
#define UDSCR_GETUP_RET 0x717159u
#define UDSCR_GETUP_NAME 0x2b4a908u
/* CUIController's second vtable: entries 1 sits, 2 on foot, 3 stands up */
#define UDSCR_PLAN_VTABLE 0x2bc07f0u
#define UDSCR_PLAN_STAND 0xb3bf00u
#define UDSCR_PLAN_STAND_SIZE 0x84u
#define UDSCR_PLAN_STAND_SHA "517ba7298af3321f25153b84dd9a300f4a2a47539bd6b2bf52c5e4518ca5aebd"
#define UDSCR_STUB 0xa40u /* on the slots' near page (free from 0x980 to 0xeff, 21 Nov) */
#define UDSCR_TRAMPOLINE 0xa60u /* the raise's first instruction, then on at +5 */
enum {
    UDSCR_OTHER = 0,
    UDSCR_UNDOCK = 1,
    UDSCR_UNDOCKED = 2,
    UDSCR_GETUP = 3,
    UDSCR_SITES = 4
};
typedef uint64_t (*udscr_fn)(void *events, void *name);
typedef void (*udscr_plan_fn)(void *controller);
