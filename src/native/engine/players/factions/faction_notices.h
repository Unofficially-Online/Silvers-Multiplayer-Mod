/* Faction notices: a company notice about player k's ship, or its own company's object, goes to player k.
 * X4 asks "is it the player faction's" and posts the notice on the universe's player: player 1.
 * Here each question records the object and slot; each post goes to that slot's player, scripts first.
 * Turn on: native_gate_faction_notices (on by default; needs native_gate_shared_listeners).
 * Limits: off in mixed Windows/Linux games (no Linux twin). Posts without a question stay player 1's.
 * History: docs/native/history/faction_notices.md */

/* How it works.
 * Each question site and each post site calls a stub on a page of ours near the image. A question gives X4's
 * answer and records the object on the thread; in factions mode an object of slot k's own company is answered
 * yes and slot k recorded. A post takes the latest yes of its own questions: slot k's ship or company means
 * player k. An immediate post on player k first goes to the scripts nobody owns, inside slot k's scope, then
 * X4 posts it on player k. A due post is forwarded later by the event order in slot k's scope. */

/* Entry points (Lua method in players/factions/lua/faction_notices_lua.h; other callers named).
 *   fnot_arm()                          gate.faction_notices(1): the probe at the session's start, after
 *                                       gate.shared_listeners(1), before the first tick
 *   fnot_restore()                      core/gate.c, the stop: every site back to X4's
 *   fnot_overlaps(source, bytes), fnot_unpatch_copy(source, copy, bytes)
 *                                       core/gate.c's pin readers: other modules' pins read X4's bytes
 *   fnot_status(out, capacity)          players/missions/mission_owners.h: a part of mpp_status's row
 *   fnot_q0..fnot_q18, fnot_p0..fnot_p16
 *                                       called by X4 through the stub page: the questions and the posts */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_faction_notices      on by default; needs native_gate_shared_listeners; off in mixed games
 *   Stop reason: none. A refused arming logs an ERROR line and company notices stay the universe player's.
 *   Status: fnot_status, part of mpp_status's row; tools read its fields by position:
 *   " notices=installed/asked/posted/moved/forwarded/unscoped/company/crossed/away". */

/* ---- The X4 sites ---- */

#define FNOT_POST_EVENT 0x99a3f0u /* EventSource::PostEvent(source, event, time, immediate) */
#define FNOT_IS_PLAYERS 0xf08b0u  /* U::IsPlayerOwned: the object is the player faction's */
#define FNOT_PAGE 0x1000u
#define FNOT_STUB 16u /* jmp [rip]; the target: one stub per site */
/* A question: a call of FNOT_IS_PLAYERS (5 bytes) or inline (6); answer 0 only records. */
typedef struct {
    unsigned rva;
    unsigned char call, answer;
} fnot_question_site;
static const fnot_question_site fnot_questions[] = {
        {0x38f6e9u, 1, 1},   /* 0   BuildStartedEvent: the build's container */
        {0x38f6feu, 1, 1},   /* 1   BuildStartedEvent: its builder */
        {0x3920f3u, 0, 1},   /* 2   StationBuiltEvent */
        {0x3977d7u, 0, 1},   /* 3   BuildFinishedComponentsEvent */
        {0x40da5du, 0, 1},   /* 4   TradeCompletedEvent: one party */
        {0x40da72u, 0, 1},   /* 5   TradeCompletedEvent: the other */
        {0x5251ceu, 0, 1},   /* 6   PlayerOwnedObjectDroppedObjectEvent: the dropping object */
        {0x6cf616u, 0, 1},   /* 7   PlayerOwnedObjectKilledObjectEvent: the killer */
        {0x6cf6afu, 0, 1},   /* 8   PlayerOwnedObjectKilledEvent: the victim */
        {0x7fe070u, 0, 1},   /* 9   BuildPlotChangedEvent */
        {0x7fe721u, 0, 1},   /* 10  BuildPlotChangedEvent */
        {0x7fead9u, 0, 0},   /* 11  PaidBuildPlotChangedEvent: a help hint follows, so no answer */
        {0x847b70u, 0, 1},   /* 12  BombAttachedEvent: the bomb */
        {0xbbcdf1u, 0, 1},   /* 13  PlayerOwnedObjectCollectedResourceEvent: the collector */
        {0xe0344au, 0, 1},   /* 14  BuildPlotChangedEvent, two posts */
        {0xe03548u, 0, 1},   /* 15  PaidBuildPlotChangedEvent */
        {0x11f9471u, 0, 1},  /* 16  TradeCompletedEvent: one party */
        {0x11f9486u, 0, 1},  /* 17  TradeCompletedEvent: the other */
        {0x11fcc7bu, 0, 1}}; /* 18  PlayerOwnedObjectCollectedResourceEvent */
#define FNOT_QUESTIONS (sizeof(fnot_questions) / sizeof(*fnot_questions))
/* A post: its questions (first, count) and its pin, from the first question to the end of the last post. */
typedef struct {
    unsigned rva;
    unsigned char first, count;
    unsigned pin, pin_size;
    const char *sha;
} fnot_post_site;
static const fnot_post_site fnot_posts[] = {
        {0x38f766u, 0, 2, 0x38f6e9u, 0x82u,
         "d7f8de2e0eb9fc66302593fb025f74a34cdec9de7573f7222f294f04afbe9a48"},
        {0x392187u, 2, 1, 0x3920f3u, 0x99u,
         "33e05dabcf5b424c97f68752499fdeb1b1734d0f8cddf6c4e9173bdfd49a159c"},
        {0x397866u, 3, 1, 0x3977d7u, 0x94u,
         "ca9843cad2507c716bbf3c776c558f201a830256b175a7bb6226b2084f50d145"},
        {0x40daccu, 4, 2, 0x40da5du, 0x74u,
         "9bcbf220ed4e7ba760224cec7dd7202b9cce60180ce426e240855f7f724f5f93"},
        {0x5252f8u, 6, 1, 0x5251ceu, 0x12fu,
         "e3a063e37b515b95e20117cd3fa5cc0212ffbc8b4f3f2b01057128d9331bb8de"},
        {0x6cf6a4u, 7, 1, 0x6cf616u, 0x93u,
         "3fc90474303e20a7c7a7fe88d4ac3fff5531bd9c0a90151f5c684509d4191680"},
        {0x6cf730u, 8, 1, 0x6cf6afu, 0x86u,
         "40d734e73f13c81dba4074639aa455de558736ac7cffb140533e2f6b881b7aa5"},
        {0x7fe143u, 9, 1, 0x7fe070u, 0xd8u,
         "0d551a55f3fc9601547693d7c7efad1acd9bf23eb77272b07d0a2cb1ebec401d"},
        {0x7fe7f9u, 10, 1, 0x7fe721u, 0xddu,
         "7cfbe612db258949045bbc6345e71a78978462b4c30fabcae9254bf59e532ca1"},
        {0x7feb8fu, 11, 1, 0x7fead9u, 0xbbu,
         "41e95ebdbfb3acc94f43d1440f6dc98a939acc4f104ee3dfc5b8c95d52cf6a2a"},
        {0x847bfcu, 12, 1, 0x847b70u, 0x91u,
         "e8433d768c200164dfa05512cebe98854c32f5d708bde28acdee52029d4b4b91"},
        {0xbbce8du, 13, 1, 0xbbcdf1u, 0xa1u,
         "ad8d3780cd98870227803ea45b781fdcc4e47dde2d7a428058263e19f3291e9e"},
        {0xe034f6u, 14, 1, 0xe0344au, 0xc4u,
         "7bc3b9b237c9ab854b6a32f1ea5830bbe8307977c87e581537653db3331fb208"},
        {0xe03509u, 14, 1, 0xe0344au, 0xc4u,
         "7bc3b9b237c9ab854b6a32f1ea5830bbe8307977c87e581537653db3331fb208"},
        {0xe035e4u, 15, 1, 0xe03548u, 0xa1u,
         "fd5dce2772a951de91818b0d34206b523da9e1550372b279863868c408c3c972"},
        {0x11f94e8u, 16, 2, 0x11f9471u, 0x7cu,
         "446fac334c0c72fae8283c9259cdc0948b31cf41e6f620577063e93ed4637f21"},
        // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    {0x11fcd15u,18,1,0x11fcc7bu,0x9fu,"362280c06ca535228da1dcc646cead4c0c1042b161edcec19a5529ce4c36054b"}};
#define FNOT_POSTS (sizeof(fnot_posts)/sizeof(*fnot_posts))
#define FNOT_SITES (FNOT_QUESTIONS+FNOT_POSTS)
static const unsigned char fnot_inline_original[6]={0xff,0x90,0x20,0x16,0x00,0x00};   /* call qword ptr [rax+0x1620] */
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* determinism/attention/view_points/view_points.h */
// clang-format on

/* ---- State ---- */

/* What a question saw, per question and thread; the post takes the latest that said yes and clears its own. */
typedef struct {
    unsigned char *object;
    unsigned company;
    uint32_t seq;
    unsigned char yes;
} fnot_record;
static _Thread_local fnot_record fnot_records[FNOT_QUESTIONS];
static _Thread_local uint32_t fnot_seq;
/* Install state (frame thread, at arming and the stop); fnot_stage is the last step or why it failed. */
static int fnot_installed, fnot_pins_checked;
static unsigned char *fnot_page;
static const char *fnot_stage = "off";
/* Counters of the status row (any thread, interlocked). */
static volatile LONG64 fnot_asked, fnot_posted, fnot_moved, fnot_forwarded, fnot_unscoped,
        fnot_company_answers, fnot_crossed, fnot_away;
/* tests: an object's true owner, X4's player faction cell, X4's post, and the scope-and-forward step */
static void *(*fnot_owner_test)(void *object);
static void *volatile *(*fnot_cell_test)(void);
static void (*fnot_post_test)(unsigned char *target, unsigned char *event, double time,
                              unsigned char immediate);
static void (*fnot_told_test)(unsigned k, unsigned char *event, double time);

/* ---- Questions ---- */

/* An object's true owner. */
static void *fnot_owner_of(void *object) {
    return fnot_owner_test ? fnot_owner_test(object) : uitrade_owner(object);
}
/* Slot k (2..N) whose own company `owner` is (the owner of slot k's ship), 0 none. */
static unsigned fnot_company(void *owner) {
    for (unsigned k = 2; owner && k <= pilot_slot_count && k <= PILOT_SLOTS; k++) {
        unsigned char *const ship = pilot_slots[k - 1].object;
        if (ship && fnot_owner_of(ship) == owner) {
            return k;
        }
    }
    return 0;
}
/* Records what question q saw on this thread. */
static void fnot_note(unsigned q, unsigned char *object, unsigned company, int yes) {
    fnot_record *const r = &fnot_records[q];
    r->object = object;
    r->company = company;
    r->yes = (unsigned char)(yes != 0);
    r->seq = ++fnot_seq;
    InterlockedIncrement64(&fnot_asked);
}
/* An inline question: X4's owner, or X4's player faction of the moment for slot k's company. */
static void *fnot_owner(unsigned q, void *object) {
    if (!object) {
        return NULL;
    }
    void *const owner = fnot_owner_of(object);
    void *volatile *const cell = fnot_cell_test ? fnot_cell_test() : uitrade_player_faction();
    void *const now = cell ? *cell : NULL;
    const unsigned company =
            owner && now && owner != now && fnot_questions[q].answer ? fnot_company(owner) : 0u;
    fnot_note(q, (unsigned char *)object, company, (owner && owner == now) || company);
    if (company) {
        InterlockedIncrement64(&fnot_company_answers);
        return now;
    }
    return owner;
}
/* A question as a call: yes when X4 says so, or for slot k's company. */
static unsigned char fnot_is_players(unsigned q, void *object) {
    if (!object) {
        return 0;
    }
    void *const owner = fnot_owner_of(object);
    void *volatile *const cell = fnot_cell_test ? fnot_cell_test() : uitrade_player_faction();
    void *const now = cell ? *cell : NULL;
    const unsigned company =
            owner && now && owner != now && fnot_questions[q].answer ? fnot_company(owner) : 0u;
    const int yes = (owner && owner == now) || company;
    fnot_note(q, (unsigned char *)object, company, yes);
    if (company) {
        InterlockedIncrement64(&fnot_company_answers);
    }
    return (unsigned char)yes;
}

/* ---- Posts ---- */

/* The slot (1..N) whose ship the object is: its pilot ship, or the ship its player sits in; 0 none. */
static unsigned fnot_ship_slot(const unsigned char *object) {
    if (!object) {
        return 0;
    }
    if (pilot_slot_count >= 1 && pilot_slots[0].object == object) {
        return 1;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].player && ((pslots[k].ship && pslots[k].ship == object) ||
                                 (k <= pilot_slot_count && pilot_slots[k - 1].object == object))) {
            return k;
        }
    }
    return 0;
}
/* X4's own post on target. */
static void fnot_x4_post(unsigned char *target, unsigned char *event, double time, unsigned char immediate) {
    if (fnot_post_test) {
        fnot_post_test(target, event, time, immediate);
        return;
    }
    ((void (*)(void *, void *, double, unsigned char))(void *)(X4P(FNOT_POST_EVENT)))(target, event, time,
                                                                                      immediate);
}
/* Post p: the latest yes of its questions says whose notice it is; then X4's post on that player.
 * Off the frame thread X4's post is unchanged. */
static void fnot_post(unsigned p, unsigned char *source, unsigned char *event, double time,
                      unsigned char immediate) {
    const fnot_post_site *const s = &fnot_posts[p];
    const fnot_record *best = NULL;
    for (unsigned i = s->first; i < (unsigned)s->first + s->count; i++) {
        if (fnot_records[i].yes && (!best || (int32_t)(fnot_records[i].seq - best->seq) > 0)) {
            best = &fnot_records[i];
        }
    }
    unsigned char *const object = best ? best->object : NULL;
    const unsigned company = best ? best->company : 0u;
    for (unsigned i = s->first; i < (unsigned)s->first + s->count; i++) {
        fnot_records[i].yes = 0;
    }
    InterlockedIncrement64(&fnot_posted);
    if (!event || !source || GetCurrentThreadId() != ui_thread) {
        if (event && (object || company)) {
            InterlockedIncrement64(&fnot_away);
        }
        fnot_x4_post(source, event, time, immediate);
        return;
    }
    unsigned k = fnot_ship_slot(object);
    if (!k) {
        k = company;
    }
    /* Player 1's ship inside another slot's scope: X4's, as it was. */
    if (k == 1 && pslot_p1 && source != pslot_p1) {
        InterlockedIncrement64(&fnot_crossed);
        fnot_x4_post(source, event, time, immediate);
        return;
    }
    unsigned char *target = source;
    if (k >= 2 && k <= PILOT_SLOTS && pslots[k].player) {
        target = pslots[k].player;
    }
    if (target != source) {
        InterlockedIncrement64(&fnot_moved);
    }
    unsigned j = 0;
    for (unsigned i = 2; i <= PILOT_SLOTS && !j; i++) {
        if (pslots[i].player && pslots[i].player == target) {
            j = i;
        }
    }
    if (!j || !immediate) {
        fnot_x4_post(target, event, time, immediate);
        return;
    }
    /* Immediate on player j: the scripts nobody owns first, in slot j's scope with its faction. */
    if (fnot_told_test) {
        fnot_told_test(j, event, time);
        InterlockedIncrement64(&fnot_forwarded);
        fnot_x4_post(target, event, time, immediate);
        return;
    }
    const int entered = pstk_scope_slot == j ? 0 : pslot_enter(j);
    if (pstk_scope_slot == j) {
        const int faction = mpp_faction_enter(j);
        pvehk_forward(j, event, time);
        InterlockedIncrement64(&fnot_forwarded);
        if (faction) {
            mpp_faction_leave(j);
        }
    } else {
        InterlockedIncrement64(&fnot_unscoped);
    }
    fnot_x4_post(target, event, time, immediate);
    if (entered) {
        (void)pslot_leave(j);
    }
}

/* ---- One function per site, for its stub ---- */

#define FNOT_I(i)                             \
    static unsigned char fnot_q##i(void *o) { \
        return fnot_is_players(i, o);         \
    }
#define FNOT_Q(i)                     \
    static void *fnot_q##i(void *o) { \
        return fnot_owner(i, o);      \
    }
#define FNOT_P(i)                                                                            \
    static void fnot_p##i(unsigned char *s, unsigned char *e, double t, unsigned char now) { \
        fnot_post(i, s, e, t, now);                                                          \
    }
FNOT_I(0)
FNOT_I(1)
FNOT_Q(2)
FNOT_Q(3)
FNOT_Q(4)
FNOT_Q(5)
FNOT_Q(6)
FNOT_Q(7)
FNOT_Q(8)
FNOT_Q(9)
FNOT_Q(10)
FNOT_Q(11)
FNOT_Q(12)
FNOT_Q(13)
FNOT_Q(14)
FNOT_Q(15)
FNOT_Q(16)
FNOT_Q(17)
FNOT_Q(18)
FNOT_P(0)
FNOT_P(1)
FNOT_P(2)
FNOT_P(3)
FNOT_P(4)
FNOT_P(5)
FNOT_P(6)
FNOT_P(7)
FNOT_P(8)
FNOT_P(9)
FNOT_P(10)
FNOT_P(11)
FNOT_P(12)
FNOT_P(13)
FNOT_P(14)
FNOT_P(15)
FNOT_P(16)
#undef FNOT_I
#undef FNOT_Q
#undef FNOT_P
static void *const fnot_targets[FNOT_SITES] = {
        (void *)fnot_q0,  (void *)fnot_q1,  (void *)fnot_q2,  (void *)fnot_q3,  (void *)fnot_q4,
        (void *)fnot_q5,  (void *)fnot_q6,  (void *)fnot_q7,  (void *)fnot_q8,  (void *)fnot_q9,
        (void *)fnot_q10, (void *)fnot_q11, (void *)fnot_q12, (void *)fnot_q13, (void *)fnot_q14,
        (void *)fnot_q15, (void *)fnot_q16, (void *)fnot_q17, (void *)fnot_q18, (void *)fnot_p0,
        (void *)fnot_p1,  (void *)fnot_p2,  (void *)fnot_p3,  (void *)fnot_p4,  (void *)fnot_p5,
        (void *)fnot_p6,  (void *)fnot_p7,  (void *)fnot_p8,  (void *)fnot_p9,  (void *)fnot_p10,
        (void *)fnot_p11, (void *)fnot_p12, (void *)fnot_p13, (void *)fnot_p14, (void *)fnot_p15,
        (void *)fnot_p16};
_Static_assert(FNOT_QUESTIONS == 19 && FNOT_POSTS == 17, "one function per site");

/* ---- Site bytes ---- */

/* Site i (questions first, then posts): its address and length. */
static unsigned fnot_site_rva(unsigned i) {
    return i < FNOT_QUESTIONS ? fnot_questions[i].rva : fnot_posts[i - FNOT_QUESTIONS].rva;
}
static unsigned fnot_site_size(unsigned i) {
    return i < FNOT_QUESTIONS && !fnot_questions[i].call ? 6u : 5u;
}
/* A site's bytes: X4's (0) or the call of its stub (1), a nop to the end of an inline question. */
static void fnot_site_bytes(unsigned i, int ours, unsigned char out[6]) {
    const unsigned rva = fnot_site_rva(i);
    if (i < FNOT_QUESTIONS && !fnot_questions[i].call && !ours) {
        memcpy(out, fnot_inline_original, 6);
        return;
    }
    const unsigned char *const to =
            ours ? fnot_page + FNOT_STUB * i : X4P(i < FNOT_QUESTIONS ? FNOT_IS_PLAYERS : FNOT_POST_EVENT);
    const int32_t rel = (int32_t)((intptr_t)to - (intptr_t)(X4P(rva) + 5));
    out[0] = 0xe8;
    memcpy(out + 1, &rel, 4);
    out[5] = 0x90;
}
/* Site i crosses a 16-byte block, so it cannot be swapped by compare-and-swap. */
static int fnot_crossing(unsigned i) {
    const unsigned rva = fnot_site_rva(i);
    return ((rva + fnot_site_size(i) - 1u) & ~15u) != (rva & ~15u);
}
/* 0 every site X4's, 1 every site ours, -1 anything else. */
static int fnot_state(void) {
    unsigned char now[6], want[6];
    int all[2] = {1, 1};
    for (unsigned i = 0; i < FNOT_SITES; i++) {
        /* The raw bytes: read_local shows X4's while the sites are ours. */
        memcpy(now, X4P(fnot_site_rva(i)), fnot_site_size(i));
        for (int ours = 0; ours <= 1; ours++) {
            if (ours && !fnot_page) {
                all[1] = 0;
                continue;
            }
            fnot_site_bytes(i, ours, want);
            if (memcmp(now, want, fnot_site_size(i))) {
                all[ours] = 0;
            }
        }
    }
    return all[0] ? 0 : all[1] ? 1 : -1;
}

/* ---- Pins and the stub page ---- */

/* Every post's pin holds; checked once. */
static int fnot_pins(void) {
    if (!fnot_pins_checked) {
        fnot_pins_checked = 1;
        for (unsigned i = 0; i < FNOT_POSTS; i++) {
            if (!hash_ok(X4P(fnot_posts[i].pin), fnot_posts[i].pin_size, fnot_posts[i].sha)) {
                fnot_pins_checked = -1;
            }
        }
    }
    return fnot_pins_checked == 1;
}
/* A page within a call's reach of every site. */
static unsigned char *fnot_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(0x847b70u)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *const p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance),
                                                  FNOT_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reach = 1;
            for (unsigned i = 0; i < FNOT_SITES; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(fnot_site_rva(i)) + 5);
                if (!(d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000)) {
                    reach = 0;
                }
            }
            if (reach) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* One stub per site: an absolute jump to its function. */
static void fnot_write_stubs(unsigned char *p) {
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    memset(p, 0xcc, FNOT_STUB * FNOT_SITES);
    for (unsigned i = 0; i < FNOT_SITES; i++) {
        memcpy(p + FNOT_STUB * i, jump, 6);
        memcpy(p + FNOT_STUB * i + 6, &fnot_targets[i], 8);
    }
}
static int fnot_stubs_intact(void) {
    unsigned char want[FNOT_STUB * FNOT_SITES];
    if (!fnot_page) {
        return 0;
    }
    fnot_write_stubs(want);
    return !memcmp(fnot_page, want, sizeof(want));
}

/* ---- Install and restore ---- */

/* A site that crosses a 16-byte block: one write while nothing runs there (the session's start, its stop). */
static int fnot_write_whole(unsigned rva, const unsigned char *expected, const unsigned char *value,
                            unsigned n) {
    unsigned char *const at = X4P(rva);
    DWORD old, ignored;
    if (memcmp(at, expected, n) || !VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    memcpy(at, value, n);
    VirtualProtect(at, n, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return 1;
}
/* Site i from X4's bytes to ours (ours = 1) or back. */
static int fnot_site_swap(unsigned i, int ours) {
    unsigned char from[6], to[6];
    fnot_site_bytes(i, !ours, from);
    fnot_site_bytes(i, ours, to);
    return fnot_crossing(i) ? fnot_write_whole(fnot_site_rva(i), from, to, fnot_site_size(i))
                            : view_cas_bytes(fnot_site_rva(i), from, to, fnot_site_size(i));
}
/* The posts first (reached only through a question's yes), then the questions; one fails: none. */
static int fnot_swap(int ours) {
    if (ours) {
        unsigned done = 0;
        for (; done < FNOT_SITES; done++) {
            if (!fnot_site_swap(FNOT_SITES - 1u - done, 1)) {
                break;
            }
        }
        if (done == FNOT_SITES) {
            return 1;
        }
        while (done--) {
            (void)fnot_site_swap(FNOT_SITES - 1u - done, 0);
        }
        return 0;
    }
    int ok = 1;
    for (unsigned i = 0; i < FNOT_SITES; i++) {
        if (!fnot_site_swap(i, 0)) {
            ok = 0;
        }
    }
    return ok;
}
/* gate.faction_notices(1): at the session's start, frame thread, before the first tick; needs the shared
 * listeners' forward. 1, or 0 and fnot_stage. */
static int fnot_arm(void) {
    if (fnot_installed) {
        return 1;
    }
    if (!pnat_base || !pvehk_forward_on) {
        fnot_stage = "forward";
        return 0;
    }
    if (!fnot_pins() || fnot_state() != 0) {
        fnot_stage = "pins";
        return 0;
    }
    if (!fnot_page) {
        fnot_page = fnot_alloc_page();
    }
    DWORD old, ignored;
    if (!fnot_page || !VirtualProtect(fnot_page, FNOT_PAGE, PAGE_READWRITE, &old)) {
        fnot_stage = "page";
        return 0;
    }
    fnot_write_stubs(fnot_page);
    if (!VirtualProtect(fnot_page, FNOT_PAGE, PAGE_EXECUTE_READ, &ignored) || !fnot_stubs_intact()) {
        fnot_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), fnot_page, FNOT_PAGE);
    fnot_asked = fnot_posted = fnot_moved = fnot_forwarded = fnot_unscoped = fnot_company_answers =
            fnot_crossed = fnot_away = 0;
    if (!fnot_swap(1)) {
        fnot_stage = "sites";
        return 0;
    }
    fnot_installed = 1;
    fnot_stage = "armed";
    return 1;
}
/* At stop: every site back (a foreign value is left); the page stays, so a call already past a site returns. */
static void fnot_restore(void) {
    if (!fnot_installed) {
        return;
    }
    if (fnot_state() == 1 && fnot_swap(0)) {
        fnot_installed = 0;
        fnot_stage = "restored";
    }
}

/* ---- Original bytes for other pins ---- */

/* While the sites are ours, another module's pin over one reads X4's own bytes (fp_patch_view in core/gate.c). */
static int fnot_overlaps(const void *source, size_t bytes) {
    const unsigned char *s = source;
    if (!fnot_installed || !image || s + bytes <= image || s >= X4P(0x6fa9000u)) {
        return 0;
    }
    for (unsigned i = 0; i < FNOT_SITES; i++) {
        const unsigned char *p = X4P(fnot_site_rva(i));
        if (p < s + bytes && p + fnot_site_size(i) > s) {
            return 1;
        }
    }
    return 0;
}
/* X4's bytes of our sites into a copy of the range at source. */
static void fnot_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!fnot_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *s = source;
    unsigned char was[6];
    for (unsigned i = 0; i < FNOT_SITES; i++) {
        const unsigned char *p = X4P(fnot_site_rva(i));
        if (!(p < s + bytes && p + fnot_site_size(i) > s)) {
            continue;
        }
        fnot_site_bytes(i, 0, was);
        for (unsigned j = 0; j < fnot_site_size(i); j++) {
            if (p + j >= s && p + j < s + bytes) {
                ((unsigned char *)copy)[p + j - s] = was[j];
            }
        }
    }
}

/* ---- Status ---- */

/* A part of mpp_status's row; the fields are read by position. */
static int fnot_status(char *out, size_t capacity) {
    status_row row = status_continue(out, capacity);
    status_key(&row, "notices");
    status_append_int(&row, fnot_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, fnot_asked);
    status_append_text(&row, "/");
    status_append_i64(&row, fnot_posted);
    status_append_text(&row, "/");
    status_append_i64(&row, fnot_moved);
    status_append_text(&row, "/");
    status_append_i64(&row, fnot_forwarded);
    status_append_text(&row, "/");
    status_append_i64(&row, fnot_unscoped);
    status_append_text(&row, "/");
    status_append_i64(&row, fnot_company_answers);
    status_append_text(&row, "/");
    status_append_i64(&row, fnot_crossed);
    status_append_text(&row, "/");
    status_append_i64(&row, fnot_away);
    return status_end(&row);
}
