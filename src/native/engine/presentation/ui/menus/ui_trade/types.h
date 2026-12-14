/* UI trade, part: X4's addresses and offsets, the hooked exports' indices, the list sizes and the
 * pin type; it defines no variable and no function. */

/* ---- X4 code this module needs ---- */

#define UITRADE_LUA_GLOBALS 11u /* X4LAN_UI_TRADE.GLOBALS in the Lua core */
#define UITRADE_PLAYER_FACTION 0x38f4bd0u
/* the dummy account: its pointer is compared, its balance getter never called (it draws) */
#define UITRADE_NULL_ACCOUNT 0x38f4bd8u
/* U::DummyAccount's balance getter (draws from the thread's RNG): compared, never called */
#define UITRADE_DUMMY_BALANCE 0x96e0a0u
#define UITRADE_OWNER_SLOT 708u /* U::Object::GetTrueOwner (+0x1620): the owner faction, 0x352b10 */
#define UITRADE_GET_TRUE_OWNER_PIN 0x352b10u
#define UITRADE_FACTION_DATA 0x280u
#define UITRADE_FACTION_ACCOUNT 0x2e0u
#define UITRADE_ACCOUNT_OF 0x3178a0u /* a handle's object */
#define UITRADE_BALANCE_SLOT 2u /* AccountClass vfunc +0x10: the balance in cents */
/* A faction's own account, made as X4 makes a container's: SMem::Allocate, then the AccountClass constructor,
 * which takes a slot of the account registry. */
#define UITRADE_ALLOCATE 0x14b7140u
#define UITRADE_ACCOUNT_NEW 0x34c780u
#define UITRADE_CONTAINER_ACCOUNT 0x3f8720u
#define UITRADE_ACCOUNT_SIZE 0x28u
/* Our own: the wrapper's jump within a hook's stride, and the most arguments an export takes. */
#define UITRADE_STUB 0x20u
#define UITRADE_ARGS 5u
/* The hooked FFI exports, in the order of uitrade_defs. */
enum {
    UITRADE_H_TRADE_RULE = 0,
    UITRADE_H_BUYABLE,
    UITRADE_H_SELLABLE,
    UITRADE_H_BUY_LIMIT,
    UITRADE_H_SELL_LIMIT,
    UITRADE_H_CLEAR_BUY_LIMIT,
    UITRADE_H_CLEAR_SELL_LIMIT,
    UITRADE_H_ADD_WARE,
    UITRADE_H_REMOVE_WARE,
    UITRADE_H_PRICE_FACTOR,
    UITRADE_H_BUILD_PRICE_FACTOR,
    UITRADE_H_BUILD_METHOD,
    UITRADE_H_WORKFORCE,
    UITRADE_H_SUPPLY_MANUAL,
    UITRADE_H_LOOP_RESERVE,
    UITRADE_H_LOOP_RESERVE_CLEAR,
    UITRADE_H_PRODUCTION_OFFERS,
    UITRADE_HOOKS
};
#define UITRADE_LUA_NAMES (sizeof(uitrade_lua_names) / sizeof(*uitrade_lua_names))
/* A pinned function: its RVA, its size and the hash of its bytes. */
typedef struct {
    unsigned rva, size;
    const char *sha;
} uitrade_pin;
#define UITRADE_PIN_COUNT (sizeof(uitrade_pin_table) / sizeof(*uitrade_pin_table))
/* U::Ship: its slot 708 is GetTrueOwner (Station, Container, Object alike) */
#define UITRADE_SHIP_VTABLE 0x2b84a98u
#define UITRADE_GET_TRUE_OWNER 0x352b10u
