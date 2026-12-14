/* Runtime IDs, part: the site table: the stacks of client-only allocations. */

/* ---- The site table: the stacks of client-only allocations ---- */

#ifndef RID_OWN_PLATFORM
#define RID_CALL(ret, target, route) {ret, ret, target, route, 0}
#define RID_BODY(start, end, route, ui_move) {start, (end) - 1u, 0, route, ui_move}
static const rid_site_t rid_sites[] = {
        /* U::UIElement: both constructors' Positional calls, and the instance factory with what it makes. */
        RID_CALL(0x80d42eu, 0x7429c0u, RID_ROUTE_UI), RID_CALL(0x80d1c7u, 0x7426d0u, RID_ROUTE_UI),
        RID_BODY(0xaf0ec0u, 0xaf10a0u, RID_ROUTE_UI, 0),
        /* U::HoloMap's constructors; U::CutsceneAnchor in the factories 0x8e0250 and 0x8e2ec0. */
        RID_BODY(0xe186c0u, 0xe18902u, RID_ROUTE_UI, 0), RID_BODY(0xe189d0u, 0xe18c12u, RID_ROUTE_UI, 0),
        RID_CALL(0x8e167eu, 0x7792f0u, RID_ROUTE_UI), RID_CALL(0x8e43d8u, 0x7791c0u, RID_ROUTE_UI),
        /* Lua::NotifyOn*: the UI's event listeners. */
        RID_CALL(0xb0ebf8u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb0edd8u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb0efe9u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb0f1f9u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb0f3d8u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb0f6b8u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb0f868u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb0fa18u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb0fbf8u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb0fdd8u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb0ffb8u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb10168u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb10318u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb104c8u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb10678u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb114c8u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb1eaa8u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb1ec88u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb1ee38u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb1efe8u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb1f198u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb1f348u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb1f528u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb1f708u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb1f8c8u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb1fab8u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0xb1fc98u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xb1feabu, 0xcc220u, RID_ROUTE_UI),
        /* The cockpit animation listeners; Modules::StartMenu. */
        RID_CALL(0x116e158u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0x116e538u, 0xcc220u, RID_ROUTE_UI),
        RID_CALL(0x116e608u, 0xcc220u, RID_ROUTE_UI), RID_CALL(0xac472du, 0xcc220u, RID_ROUTE_UI),
        /* Slot 6 (not the probe's frame) and slot 10. */
        RID_BODY(0xb3bad0u, 0xb3bb9eu, RID_ROUTE_UI, 1), RID_BODY(0x121c1f0u, 0x121c25au, RID_ROUTE_UI, 0),
        /* UI::ICom: a message and what its start makes, CMessageManager::CreateSource, the message config
         * listener. */
        RID_CALL(0xaddb73u, 0xcc220u, RID_ROUTE_VIEW), RID_BODY(0xada7a0u, 0xada9e8u, RID_ROUTE_VIEW, 0),
        RID_BODY(0xae9050u, 0xae9568u, RID_ROUTE_VIEW, 0), RID_CALL(0xae885au, 0xcc220u, RID_ROUTE_VIEW),
        /* CMessageManager's listener of U::POIAddedEvent: a point of interest's action container, one ID per
         * action, as often as this client's UI registered messages for it. */
        RID_BODY(0xadacb0u, 0xadb00bu, RID_ROUTE_VIEW, 0),
        /* The manager's fourth way to that container (0xad8610): a player coming into a ship. */
        RID_BODY(0xad8610u, 0xad8813u, RID_ROUTE_VIEW, 0),
        /* The fifth way (0xad96d0): a script setting a player's target; the container is made at the first
         * ask. */
        RID_BODY(0xad96d0u, 0xad9882u, RID_ROUTE_VIEW, 0),
        /* The sixth and last way (0xad9960, the mission objective scanner), the same first-time ask. */
        RID_BODY(0xad9960u, 0xad9e0cu, RID_ROUTE_VIEW, 0),
        /* EffectObject, FogVolume, LensFlare, Stardust: the two constructors' Positional calls;
         * EffectObjectCreator. */
        RID_CALL(0x8e1b44u, 0x7429c0u, RID_ROUTE_VIEW), RID_CALL(0x8e48a6u, 0x7426d0u, RID_ROUTE_VIEW),
        RID_CALL(0xd9d312u, 0x7429c0u, RID_ROUTE_VIEW), RID_CALL(0x8e4bbeu, 0x7426d0u, RID_ROUTE_VIEW),
        RID_CALL(0xe233feu, 0x7429c0u, RID_ROUTE_VIEW), RID_CALL(0xe233aeu, 0x7426d0u, RID_ROUTE_VIEW),
        RID_CALL(0xe417aeu, 0x7429c0u, RID_ROUTE_VIEW), RID_CALL(0xe4175eu, 0x7426d0u, RID_ROUTE_VIEW),
        RID_CALL(0xd7313cu, 0xcc220u, RID_ROUTE_VIEW), RID_CALL(0xd70c1bu, 0xcc220u, RID_ROUTE_VIEW),
        /* AI::NavSplineCalculator's sweep test (0xecc6f0): its query sphere, made and deleted on a pathing
         * worker. */
        RID_CALL(0xecc728u, 0xb82d0u, RID_ROUTE_VIEW),
        /* The same pathing job's query box (0xec0cb0), made at its start and deleted on every way out. */
        RID_CALL(0xec0db8u, 0xb83b0u, RID_ROUTE_VIEW),
        /* The player entity's two query spheres (U::Player::vfunc674): the local player's own. */
        RID_CALL(0x711ab6u, 0xb82d0u, RID_ROUTE_VIEW), RID_CALL(0x711bf9u, 0xb82d0u, RID_ROUTE_VIEW),
        /* The player camera's collision sphere: made when this client's own camera leaves the cockpit. */
        RID_CALL(0x706261u, 0xb82d0u, RID_ROUTE_VIEW), RID_CALL(0x70608eu, 0xb82d0u, RID_ROUTE_VIEW)};
_Static_assert(sizeof(rid_sites) / sizeof(*rid_sites) == RID_SITES, "RID_SITES (types.h) counts rid_sites");
static const rid_body_t rid_local_bodies[] = {
        {0xaf0ec0u, 0x1e0u, "ae79899a9a827afd1c6fe4f3e073e52cb9afb281834e1f6fdebbfb8b79d33678"},
        {0xe186c0u, 0x242u, "cde2f87692a83176598cf57485e827c792d09e80bb73847a835620e7a5d39198"},
        {0xe189d0u, 0x242u, "d90d3e7d011e4eb2f6e97fc1a34f793d9dbea88a610ede13909650902f40e32c"},
        {0xada7a0u, 0x248u, "cc73ccaee5d464051845bbf7d696ff7d5b3afc2622e4e19b78d465dd9c729d39"},
        {0xadacb0u, 0x35bu, "09cf2c62308b1447c09b0d5ba608f9793dc80ee230941592027cfb9e2f9a13e8"},
        {0xad8610u, 0x203u, "35a8a4b8e80566ec602b3a2f6b13e1b5ea93d05d1ca84685ccdfceff2cda0d6d"},
        {0xad96d0u, 0x1b2u, "8d8bb816cd9a7d6912cd7f7a74bfd4ac3c0d584da5ff9b4a6b53265e844da81b"},
        {0xad9960u, 0x4acu, "6c1c64ff427dba202da69181342c946ece5cb281bac29dde0b8461e1c2da4dda"},
        {0xae9050u, 0x518u, "e82ea5ab07935a100dfdd738182a37ee5ddb73468bd31f570bab71657831c59b"},
        {0xb3bad0u, 0xceu, "87a23ed23ef4be0fdf493a983342282860054eb3eb14f2388e134abc88762261"},
        {0x121c1f0u, 0x6au, "5d20ad384ae9ce74bb15625b923fd33638ad20d3f9e553c5d9cb7d264b20ed6f"},
        {RID_ALLOCATE, 0x161u, "3c6bc6a1e9200a38f67b8fb5b258ed984750257f9f8cd54996491b7e04defea1"}};
_Static_assert(sizeof(rid_local_bodies) / sizeof(*rid_local_bodies) == RID_LOCAL_BODIES,
               "RID_LOCAL_BODIES (types.h) counts rid_local_bodies");
#endif
