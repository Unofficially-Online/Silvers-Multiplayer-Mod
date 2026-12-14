/* Pilot attack, shared C part (C in both builds: at its place in pilot_attack.h, at the top of the Rust
 * build's rust.h): the thread's owner slot tests read, and the owner and faction-cell hooks the shell cannot
 * spell (a function answering a pointer to a volatile). The Rust module reads and writes them through
 * imports. */

static _Thread_local unsigned
        patk_owner_slot; /* the slot whose own company the attacker of this thread's vfunc126 is */
static void *(*patk_owner_test)(void *object); /* tests: an object's true owner */
static void *volatile *(*patk_cell_test)(void); /* tests: X4's player faction cell */
static void *uitrade_owner(void *object);
static void *volatile *uitrade_player_faction(void); /* presentation/ui/menus/ui_trade.h */
