/* Foot agent: a walking player 2..N keeps its own crowd agent when the gate moves it between rooms.
 * X4 moves a player's crowd agent only in ConnectTo. The gate changes a slot's room without it, so the
 * player's feet were written into another entity's agent. Before each Move of a slot's player a stale agent
 * is released as ConnectTo would, and X4 asks for a new one where the player stands.
 * Turn on: part of native_gate_pilot_foot_bodies (on by default). No stop reason: no pins, no change.
 * History: docs/native/history/pilot_foot_agent.md */

/* How it works.
 * A walking player is an agent of the crowd of the walkable room it stands in; the entity keeps the
 * agent's index. Before each Move of a slot's player, the agent at that index in its walkable's crowd must
 * be its own. When it is not, the agent it had is taken out of the crowd it was added to, as ConnectTo
 * does, and the index becomes -1. X4's own Move then asks for an agent in the new crowd. */

/* Entry points.
 *   pfagent_install(on)     players/on_foot/pilot_foot_body.h pfbody_moves_install: at arming and restore;
 *                           sets pt_slot_agent
 *   pfagent_check(k, self)  players/player_timer.h through pt_slot_agent: before slot k's Move, in its scope,
 *                           UI thread, every PC at the same point of the frame */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_foot_bodies   on by default; this part is installed with its room change
 *   No stop reason: when a pin differs, a slot's player keeps the index X4 left it.
 *   Status: agent=installed/checks/kept/stale/foreign/removed/none/faults in the bodies' row (pfbody_status).
 *   stale: the index named no agent of the player's; foreign: another entity's; removed: its old agent taken
 *   out; none: no walkable or no helper where it stands. */

/* ---- X4 code and layout ---- */

#define PFAGENT_INDEX 0x420u /* Entity: its crowd agent's index (int32, -1 none) */
#define PFAGENT_ID 0x8u /* Component: its runtime ID */
#define PFAGENT_SIZE 0x270u /* dtCrowdAgent */
#define PFAGENT_OWNER 0x200u /* agent: its params' user data, the entity's ID */
#define PFAGENT_HELPER_CROWD 0x10u
#define PFAGENT_CACHE 0x6cf21f8u /* AI::NavMeshCache * */
#define PFAGENT_CACHE_LOCK 0xa0u
/* helpers by object ID: head; root at head +8; node +8/+0x10 children, +0x20 key, +0x28 helper */
#define PFAGENT_CACHE_MAP 0xd0u
#define PFAGENT_WALKABLE 0x75b5f0u
#define PFAGENT_WALKABLE_SIZE 0x184u
#define PFAGENT_WALKABLE_SHA "c5003016ebb044f24bc33276d42569ca67c792248f9a8e11f415cb2611061658"
#define PFAGENT_HELPER 0x75b300u
#define PFAGENT_HELPER_SIZE 0xc5u
#define PFAGENT_HELPER_SHA "f287a6f384bf28749d940b4061fdd6b2631b32ed2bc6cabb24ccfd1b94f253cf"
#define PFAGENT_REMOVE 0x10869d0u
#define PFAGENT_REMOVE_SIZE 0xd1u
#define PFAGENT_REMOVE_SHA "6a68eb9a6b9a4e11d9a8711806651d273bce7647b11564036790b3680e252205"
/* Player::Move: the index test, the walkable, the helper, the write, vfunc 938 */
#define PFAGENT_MOVE_PART 0x71325du
#define PFAGENT_MOVE_PART_SIZE 0xf9u
#define PFAGENT_MOVE_PART_SHA "9d670ce6b5b8a9d16bb4bc96048929d00bf9aea26177f7e0d4c6993d15322047"
/* Our limits on reading X4's data: the cache map's depth, and a crowd's agent count. */
#define PFAGENT_DEPTH 64u
#define PFAGENT_AGENTS_MAX 4096
typedef void **(*pfagent_walkable_fn)(void *entity, void **out, unsigned char walkable);
typedef void *(*pfagent_helper_fn)(void *object);
typedef void **(*pfagent_remove_fn)(void *helper, void **out, int index);

/* ---- State ---- */

/* X4's three functions, set at install (a test may set its own). The installed flag and the counters are
 * declared in pilot_foot_body.h: its status row prints them. */
static pfagent_walkable_fn pfagent_walkable;
static pfagent_helper_fn pfagent_helper;
static pfagent_remove_fn pfagent_remove;
static const unsigned char *pfagent_cache_test; /* tests: the cache object in place of *PFAGENT_CACHE */
/* UI thread: per slot, the walkable and index where its agent was last its own. */
static struct {
    uint64_t walk;
    int32_t index;
    int known;
} pfagent_where[PILOT_SLOTS + 1];

/* ---- Finding a walkable's crowd ---- */

/* The helper of the object with this runtime ID, as 0x75b300 finds it, under the cache's lock; NULL none. */
static void *pfagent_helper_of(uint64_t id) {
    const unsigned char *cache = pfagent_cache_test;
    if (!cache && !read_local(X4P(PFAGENT_CACHE), &cache, 8)) {
        return NULL;
    }
    if (!cache || !id) {
        return NULL;
    }
    CRITICAL_SECTION *lock =
            pfagent_cache_test ? NULL : (CRITICAL_SECTION *)(void *)(cache + PFAGENT_CACHE_LOCK);
    const unsigned char *head = cache + PFAGENT_CACHE_MAP, *best = head, *at = NULL;
    void *helper = NULL;
    uint64_t key = 0;
    int ok = 1;
    if (lock) {
        EnterCriticalSection(lock);
    }
    if (!read_local(head + 8, &at, 8)) {
        ok = 0;
    }
    for (unsigned depth = 0; ok && at; depth++) {
        const unsigned char *next = NULL;
        if (depth >= PFAGENT_DEPTH || !read_local(at + 0x20, &key, 8)) {
            ok = 0;
            break;
        }
        if (key < id) {
            ok = read_local(at + 0x10, &next, 8);
        } else {
            best = at;
            ok = read_local(at + 8, &next, 8);
        }
        at = next;
    }
    /* As 0x75b300: the first node whose key is not below the ID; its helper when the key is the ID. */
    if (ok && best != head &&
        (!read_local(best + 0x20, &key, 8) || key != id || !read_local(best + 0x28, &helper, 8))) {
        helper = NULL;
    }
    if (lock) {
        LeaveCriticalSection(lock);
    }
    return ok && best != head ? helper : NULL;
}
/* The agent at index of a helper's crowd, when it is active and the entity's (its ID as user data). */
static int pfagent_owns(void *helper, int32_t index, uint64_t id) {
    const unsigned char *crowd = NULL, *agents = NULL;
    int32_t count = 0;
    unsigned char active = 0;
    uint64_t owner = 0;
    if (!helper || index < 0 || !read_local((unsigned char *)helper + PFAGENT_HELPER_CROWD, &crowd, 8) ||
        !crowd || !read_local(crowd, &count, 4) || !read_local(crowd + 8, &agents, 8) || !agents ||
        count < 0 || count > PFAGENT_AGENTS_MAX || index >= count) {
        return 0;
    }
    const unsigned char *agent = agents + (size_t)index * PFAGENT_SIZE;
    return read_local(agent, &active, 1) && active && read_local(agent + PFAGENT_OWNER, &owner, 8) &&
           owner == id;
}

/* ---- The check before a slot's Move ---- */

/* Before slot k's Move, in its scope: its index names its own agent where it stands, or -1. */
static void pfagent_check(unsigned k, void *self) {
    unsigned char *player = self;
    int32_t index = -1;
    uint64_t id = 0;
    void *walk = NULL, *helper = NULL;
    uint64_t walk_id = 0;
    int fault = 0;
    if (!pfagent_installed || k < 2 || k > PILOT_SLOTS || !player || pslots[k].player != player) {
        return;
    }
    if (!read_local(player + PFAGENT_INDEX, &index, 4) || !read_local(player + PFAGENT_ID, &id, 8)) {
        return;
    }
    if (index < 0) {
        pfagent_where[k].known = 0;
        return;
    }
    InterlockedIncrement64(&pfagent_checks);
    __try {
        void **out = pfagent_walkable(player, &walk, 1);
        walk = out ? *out : NULL;
        helper = walk ? pfagent_helper(walk) : NULL;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        InterlockedIncrement64(&pfagent_faults);
        return;
    }
    if (walk && !read_local((unsigned char *)walk + PFAGENT_ID, &walk_id, 8)) {
        return;
    }
    if (helper && pfagent_owns(helper, index, id)) {
        pfagent_where[k].walk = walk_id;
        pfagent_where[k].index = index;
        pfagent_where[k].known = 1;
        InterlockedIncrement64(&pfagent_kept);
        return;
    }
    InterlockedIncrement64(&pfagent_stale);
    if (!helper) {
        InterlockedIncrement64(&pfagent_none);
    } else {
        const unsigned char *crowd = NULL, *agents = NULL;
        int32_t count = 0;
        unsigned char active = 0;
        uint64_t owner = 0;
        if (read_local((unsigned char *)helper + PFAGENT_HELPER_CROWD, &crowd, 8) && crowd &&
            read_local(crowd, &count, 4) && read_local(crowd + 8, &agents, 8) && agents && index < count &&
            read_local(agents + (size_t)index * PFAGENT_SIZE, &active, 1) && active &&
            read_local(agents + (size_t)index * PFAGENT_SIZE + PFAGENT_OWNER, &owner, 8) && owner != id) {
            InterlockedIncrement64(&pfagent_foreign);
        }
    }
    /* ConnectTo's part: out of the crowd it was added to, when its agent there is still its own. */
    if (pfagent_where[k].known && pfagent_where[k].index == index && pfagent_where[k].walk != walk_id) {
        void *old = pfagent_helper_of(pfagent_where[k].walk);
        if (old && pfagent_owns(old, index, id)) {
            void *found = NULL;
            __try {
                pfagent_remove(old, &found, index);
                InterlockedIncrement64(&pfagent_removed);
            } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                         : EXCEPTION_CONTINUE_SEARCH) {
                InterlockedIncrement64(&pfagent_faults);
            }
        }
    }
    pfagent_where[k].known = 0;
    *(volatile int32_t *)(player + PFAGENT_INDEX) =
            -1; /* X4's Move asks for one where it stands (vfunc 938) */
}

/* ---- Install and restore ---- */

/* on: pins checked, X4's functions taken, the check hooked before each slot's Move. off: unhooked. */
static void pfagent_install(int on) {
    if (on && !pfagent_installed) {
        if (!hash_ok(X4P(PFAGENT_WALKABLE), PFAGENT_WALKABLE_SIZE, PFAGENT_WALKABLE_SHA) ||
            !hash_ok(X4P(PFAGENT_HELPER), PFAGENT_HELPER_SIZE, PFAGENT_HELPER_SHA) ||
            !hash_ok(X4P(PFAGENT_REMOVE), PFAGENT_REMOVE_SIZE, PFAGENT_REMOVE_SHA) ||
            !hash_ok(X4P(PFAGENT_MOVE_PART), PFAGENT_MOVE_PART_SIZE, PFAGENT_MOVE_PART_SHA)) {
            return;
        }
        pfagent_walkable = (pfagent_walkable_fn)(void *)X4P(PFAGENT_WALKABLE);
        pfagent_helper = (pfagent_helper_fn)(void *)X4P(PFAGENT_HELPER);
        pfagent_remove = (pfagent_remove_fn)(void *)X4P(PFAGENT_REMOVE);
        memset(pfagent_where, 0, sizeof(pfagent_where));
        pt_slot_agent = pfagent_check;
        pfagent_installed = 1;
    } else if (!on && pfagent_installed) {
        pt_slot_agent = NULL;
        pfagent_installed = 0;
    }
}
