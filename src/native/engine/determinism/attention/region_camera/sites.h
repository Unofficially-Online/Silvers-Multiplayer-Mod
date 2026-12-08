/* Region camera, part: the patch sites: rip-relative loads (rc_sites), e8 calls (rc_calls), 7-byte jumps (rc_jumps),
 * and the call indices the code names. */

/* The object a policy site's thunk reads: none, r12 (component), r12 (mass traffic object: its zone), rdi
 * (component). */
enum {
    RC_OBJ_NONE,
    RC_OBJ_R12,
    RC_OBJ_R12_TRAFFIC,
    RC_OBJ_RDI
};
enum {
    RC_SLOT_MANAGER,
    RC_SLOT_UNIVERSE,
    RC_SLOT_MANAGER2,
    RC_SLOT_SETTINGS
};
/* The effects' visible distance: X4's detail settings object (+0x24 the player's effect distance, 0.0..1.0)
 * and the session's stand-in for it on the page, which the page's fourth slot points at. */
#define RC_SETTINGS 0x6cf1910u
#define RC_SETTINGS_SHADOW 0x40u
/* X4's own value for a profile without the setting (0x121efb7), every client's */
#define RC_EFFECT_DISTANCE 0.5f
#define RC_SITES 26u
#define RC_CALLS 69u
#define RC_SCAN_CALL 68u /* 0xee92ff in 0xee7290's candidate loop: 0x768f40(region, &position) (field_scan) */
#define RC_FILL_AREA_CALL 42u /* 0xee6d32 in the refresh 0xee6a80: 0x78a690, a node's resource area */
#define RC_FILL_REFRESH_CALL 43u /* 0xeeb98a in the render pass 0xeeb650: the refresh 0xee6a80 */
#define RC_VIEW_STEP_CALL 41u /* 0x9fe48b in UniverseFrameUpdate: Scene::Step of B */
#define RC_VIEW_ANCHOR_CALL 54u /* 0x97e4f9 in 0x97dff0: Scene anchor 0xbd410(scene, &zone, rebase) */
#define RC_SOUND_CALL 39u /* 39 0x14eefdf FloatState, 40 0x14eeee5 the choice 0x14f2550, both in 0x14eed60 */
/* 36 GetOffset 0x5f4d7a in Highway::vfunc674, 37 its 0x5f7a50 at 0x5f4fee, 38 UniverseFrameUpdate's at
 * 0x9fe3fd */
#define RC_HWROW_CALL 36u
#define RC_HWROW_RING 65536u
/* 0x7e5346 in ShipExtraSmall::vfunc876: the soft target 0x9fcd70 (mov rcx, rsi: the ship) */
#define RC_XS_TARGET_CALL 35u
#define RC_XS_EXTERNAL_CALL 20u /* 0x7e5412 in ShipExtraSmall::vfunc876: IsExternalViewActive 0x9fc0e0 */
#define RC_XS_DISTANCE_CALL 21u /* 0x7e541e: GetCachedDistanceSqToCamera 0x3e40a0(ship) */
/* 22 the Crystal pass (group mining), 23..31 highway scene anchor walks, 32/33 booster, 34 Zone::vfunc921 */
#define RC_PROBE_CALL 22u
#define RC_PROBE_SITES 13u
#define RC_JUMPS 10u
#define RC_SHAPE_UPDATE_CALL 18u /* 0xbffb7 in Body_UpdateShape 0xbff80: 0xc2c00(holder, owner, force) */
/* 0xc2dac in 0xc2c00: 0xc2810(holder, owner), the next refresh's interval */
#define RC_SHAPE_INTERVAL_CALL 19u
/* 0x82ee9e, 0x831a54, 0x831ab9: 0x8aacb0 (switch a traffic object on); then 0x8ad25d */
#define RC_ACTIVATE_CALL 14u
#define RC_COLLECT_CALL 17u /* 0x8ad25d in 0x8ad220: 0x8afaf0, the zone's objects with cached waypoints */
#define RC_ZONE_TEST_CALL 12u /* 0x83f26f in 0x83ef20: 0x3e35d0, component vs camera (view caches) */
/* 0x8ab419 in 0x8ab1e0: 0x979ef0, the camera in the frame zone (view caches) */
#define RC_LANE_CAMERA_CALL 13u
#define RC_PINS 161u
#define RC_THUNK_SITES 10u
#define RC_CONTEXT_CALL 11u /* index of SetParent's 0x97dff0 call in rc_calls */
#define RC_EFFECT_ROW_RING 65536u
#define RC_EFFECT_ATTEMPTS 0x6adfd28u /* EffectObject creations tried (0xd717a0) */
#define RC_EFFECT_CULLS 0x6adfd2cu /* of which culled by the camera distance */
typedef struct {
    unsigned rva;
    unsigned char prefix[3], slot, group, object;
} rc_site_t;
static const rc_site_t rc_sites[RC_SITES] = {
        {0xeea964u, {0x4c, 0x8b, 0x0d}, RC_SLOT_MANAGER, RC_REGION, RC_OBJ_NONE},
        {0xeea9cbu, {0x4c, 0x8b, 0x0d}, RC_SLOT_MANAGER, RC_REGION, RC_OBJ_NONE},
        {0x9fcc20u, {0x48, 0x8b, 0x0d}, RC_SLOT_MANAGER, RC_REGION, RC_OBJ_NONE},
        {0xedc5ebu, {0x48, 0x8b, 0x0d}, RC_SLOT_MANAGER, RC_FIELDS, RC_OBJ_NONE},
        {0xee086au, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_FIELDS, RC_OBJ_NONE},
        {0xee0939u, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_FIELDS, RC_OBJ_NONE},
        {0xee28e5u, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_FIELDS, RC_OBJ_NONE},
        {0x83f00au, {0x48, 0x8b, 0x05}, RC_SLOT_MANAGER, RC_TRAFFIC, RC_OBJ_R12},
        {0x83f23du, {0x48, 0x8b, 0x05}, RC_SLOT_MANAGER, RC_TRAFFIC, RC_OBJ_R12},
        {0x83f35bu, {0x4c, 0x8b, 0x05}, RC_SLOT_MANAGER, RC_TRAFFIC, RC_OBJ_R12},
        {0x8ab2a7u, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_TRAFFIC, RC_OBJ_R12_TRAFFIC},
        {0x8ab359u, {0x48, 0x8b, 0x05}, RC_SLOT_MANAGER, RC_TRAFFIC, RC_OBJ_R12_TRAFFIC},
        {0x8be7aeu, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_TRAFFIC, RC_OBJ_RDI},
        {0x8be7dfu, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_TRAFFIC, RC_OBJ_RDI},
        {0x8be85bu, {0x48, 0x8b, 0x15}, RC_SLOT_MANAGER, RC_TRAFFIC, RC_OBJ_RDI},
        {0x9fcba0u, {0x48, 0x8b, 0x0d}, RC_SLOT_MANAGER, RC_EFFECTS, RC_OBJ_NONE},
        {0x5f4a85u, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_HIGHWAY, RC_OBJ_RDI},
        {0x5f4d30u, {0x48, 0x8b, 0x0d}, RC_SLOT_UNIVERSE, RC_HIGHWAY, RC_OBJ_RDI},
        {0x83ff38u, {0x48, 0x8b, 0x0d}, RC_SLOT_MANAGER2, RC_SCENES, RC_OBJ_NONE},
        {0x5f9711u, {0x48, 0x8b, 0x0d}, RC_SLOT_MANAGER2, RC_SCENES, RC_OBJ_NONE},
        {0x5f98d8u, {0x48, 0x8b, 0x0d}, RC_SLOT_MANAGER2, RC_SCENES, RC_OBJ_NONE},
        {0x6ce5ccu, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_CONTEXT, RC_OBJ_NONE},
        {0xeec6f0u, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_FIELD_FILL, RC_OBJ_NONE},
        {0x82f224u, {0x48, 0x8b, 0x05}, RC_SLOT_MANAGER, RC_TRAFFIC_VIEWS, RC_OBJ_NONE},
        {0x82f23cu, {0x48, 0x8b, 0x05}, RC_SLOT_UNIVERSE, RC_TRAFFIC_VIEWS, RC_OBJ_NONE},
        {0xd715e0u,
         {0x48, 0x8b, 0x05},
         RC_SLOT_SETTINGS,
         RC_EFFECTS,
         RC_OBJ_NONE}}; /* the effect's visible distance: the settings (rax, +0x24 at 0xd715fe) */
typedef struct {
    unsigned rva, target;
    unsigned char group, move[6];
} rc_call_t; /* move: one or two register moves of 3 bytes before the jump */
/* e8 call sites (rva of the e8) and their original targets; stub i replaces call i.
 * move: three bytes the stub runs before its jump (the policy's object into a
 * free volatile register: mov r8, r12 / mov rcx, r12), none when zero. */
static const rc_call_t rc_calls[RC_CALLS] = {
        {0xedc57au, 0x9fc950u, RC_FIELDS, {0, 0, 0}},
        {0x83f2ffu, 0x9fcad0u, RC_TRAFFIC, {0x4d, 0x89, 0xe0}},
        {0x8ab40au, 0x9f9eb0u, RC_TRAFFIC, {0x4c, 0x89, 0xe1}},
        {0xd74ac6u, 0xd73060u, RC_EFFECT_ROWS, {0, 0, 0}},
        {0x9fe2e0u, 0x9f9da0u, RC_HIGHWAY, {0, 0, 0}},
        {0x9fe337u, 0x9f9da0u, RC_HIGHWAY, {0, 0, 0}},
        {0x83ff84u, 0x9fca10u, RC_SCENES, {0, 0, 0}},
        {0x5f975eu, 0x9fc950u, RC_SCENES, {0, 0, 0}},
        {0x5f97fau, 0x9f9eb0u, RC_SCENES, {0, 0, 0}},
        {0x5f9809u, 0x9fca10u, RC_SCENES, {0, 0, 0}},
        {0x5f9923u, 0x9fca10u, RC_SCENES, {0, 0, 0}},
        {0x6ce60du, 0x97dff0u, RC_CONTEXT, {0, 0, 0}},
        {0x83f26fu, 0x3e35d0u, RC_POLICY, {0, 0, 0}},
        {0x8ab419u, 0x979ef0u, RC_POLICY, {0, 0, 0}},
        {0x82ee9eu, 0x8aacb0u, RC_POLICY, {0, 0, 0}},
        {0x831a54u, 0x8aacb0u, RC_POLICY, {0, 0, 0}},
        {0x831ab9u, 0x8aacb0u, RC_POLICY, {0, 0, 0}},
        {0x8ad25du, 0x8afaf0u, RC_POLICY, {0, 0, 0}},
        {0xbffb7u, 0xc2c00u, RC_SHAPE_REFRESH, {0, 0, 0}},
        {0xc2dacu, 0xc2810u, RC_SHAPE_REFRESH, {0, 0, 0}},
        {0x7e5412u, 0x9fc0e0u, RC_XS, {0, 0, 0}},
        {0x7e541eu, 0x3e40a0u, RC_XS, {0, 0, 0}},
        {0x73f6a3u, 0x3e3a60u, RC_MINING, {0, 0, 0}},
        {0x5ec5ccu, 0x9f9da0u, RC_PROBE, {0, 0, 0}},
        {0x5edf47u, 0x9f9da0u, RC_PROBE, {0, 0, 0}},
        {0x5ee8ceu, 0x9f9da0u, RC_PROBE, {0, 0, 0}},
        {0x5ef31du, 0x9f9da0u, RC_PROBE, {0, 0, 0}},
        {0x5f155fu, 0x9f9da0u, RC_PROBE, {0, 0, 0}},
        {0xda0a6du, 0x9f9da0u, RC_PROBE, {0, 0, 0}},
        {0xda0cf6u, 0x9f9da0u, RC_PROBE, {0, 0, 0}},
        {0xda0ff1u, 0x9f9da0u, RC_PROBE, {0, 0, 0}},
        {0xda161bu, 0x9f9da0u, RC_PROBE, {0, 0, 0}},
        {0x5ec3d1u, 0x3e35d0u, RC_PROBE, {0, 0, 0}},
        {0x5ec414u, 0x3e3d80u, RC_PROBE, {0, 0, 0}},
        {0x8408a0u, 0x97a300u, RC_PROBE, {0, 0, 0}},
        {0x7e5346u, 0x9fcd70u, RC_XS, {0x48, 0x89, 0xf1}},
        {0x5f4d7au, 0x97a300u, RC_HIGHWAY_ROWS, {0, 0, 0}},
        {0x5f4feeu, 0x5f7a50u, RC_HIGHWAY_ROWS, {0, 0, 0}},
        {0x9fe3fdu, 0x5f7a50u, RC_HIGHWAY_ROWS, {0, 0, 0}},
        {0x14eefdfu, 0x14ddc90u, RC_SOUND, {0, 0, 0}},
        {0x14eeee5u, 0x14f2550u, RC_SOUND, {0, 0, 0}},
        {0x9fe48bu, 0xba600u, RC_VIEW_SCENES, {0, 0, 0}},
        {0xee6d32u, 0x78a690u, RC_FIELD_FILL, {0, 0, 0}},
        {0xeeb98au, 0xee6a80u, RC_FIELD_FILL, {0, 0, 0}},
        {0x834c95u, 0x82d680u, RC_TRAFFIC_ROWS, {0, 0, 0}}, /* Zone::Move: rdx is the zone already */
        {0x834ca9u, 0x831390u, RC_TRAFFIC_ROWS, {0x4c, 0x89, 0xf2}}, /* Zone::Move: mov rdx, r14 (the zone) */
        {0x8ac5afu, 0x91eec0u, RC_TRAFFIC_ROWS, {0, 0, 0}},
        {0x8abbb4u, 0x3dde10u, RC_TRAFFIC_PASS, {0, 0, 0}},
        {0x8ac0dau, 0x3dde10u, RC_TRAFFIC_PASS, {0, 0, 0}},
        {0x8ac6a3u, 0x3dde10u, RC_TRAFFIC_PASS, {0, 0, 0}},
        {0x8ac354u, 0x6e59b0u, RC_TRAFFIC_PASS, {0, 0, 0}},
        {0x8ac8fcu, 0x6e59b0u, RC_TRAFFIC_PASS, {0, 0, 0}},
        {0x8ac642u, 0x8c0180u, RC_TRAFFIC_PASS, {0, 0, 0}},
        {0x8acc2cu, 0xfb36d0u, RC_TRAFFIC_PASS, {0, 0, 0}},
        {0x97e4f9u, 0xbd410u, RC_VIEW_SCENES, {0, 0, 0}},
        {0x8be72au, 0x3db8a0u, RC_TRAFFIC_ROWS, {0, 0, 0}},
        {0xd723e8u,
         0x9fcb90u,
         RC_POLICY,
         {0x49, 0x89, 0xe8}}, /* EffectObject creation's camera: mov r8, rbp (its frame); the owner in r9 */
        {RCF_RSIM_SECTOR_SITE, RCF_CACHED_SECTOR, RC_REGION, {0, 0, 0}},
        {RCF_RSIM_CLUSTER_SITE, RCF_CACHED_CLUSTER, RC_REGION, {0, 0, 0}},
        {RCF_RSIM_POSITION_SITE, RCF_CACHED_POSITION, RC_REGION, {0, 0, 0}}, /* region 'sim' */
        {RCF_FV_OFFSET_SITE, RCF_CAMERA_OFFSET, RC_FIELD_FILL, {0, 0, 0}},
        {RCF_FV_GTR_SITE,
         RCF_GTR,
         RC_FIELD_FILL,
         {0x49, 0x89, 0xf0}}, /* 'views' in Field::vfunc10: mov r8, rsi (the field) */
        {RCF_FS_RUN_SITE, RCF_REGION_PASS, RC_FIELD_STORES, {0, 0, 0}},
        {RCF_FS_REMOVED_SITE, RCF_REMOVED_FIELDS, RC_FIELD_STORES, {0, 0, 0}},
        {RCF_FS_GENERATE_SITE, RCF_GENERATE, RC_FIELD_STORES, {0, 0, 0}},
        {RCF_FS_EXCLUDE_SITE, RCF_EXCLUDE, RC_FIELD_STORES, {0, 0, 0}},
        {RCF_FS_RETURN_SITE, RCF_RETURN_RECORD, RC_FIELD_STORES, {0, 0, 0}}, /* field_stores */
        {RCF_EFFECT_DISTANCE_SITE,
         RCF_CACHED_DISTANCE,
         RC_REGION,
         {0, 0, 0}}, /* region 'sim': EffectField::vfunc10's distance */
        {RCF_SCAN_SITE,
         RCF_REGION_DENSITY,
         RC_FIELD_SCAN,
         {0x49, 0x89, 0xe0, 0x4d, 0x89,
          0xe9}}}; /* field_scan: mov r8, rsp (the candidate loop's frame); mov r9, r13 (its field) */
/* Jumps (7-byte instructions replaced by jmp rel32 + 66 90 into a thunk that resumes at a later address). */
typedef struct {
    unsigned rva, resume;
    unsigned char original[7], group;
} rc_jump_t;
/* A jump site's original bytes as the running build has them (x4/builds.h X4EXPECT). */
#define RC_JUMP_ORIGINAL(i) ((const unsigned char *)X4EXPECT(rc_jumps[i].rva, rc_jumps[i].original, 7))
static const rc_jump_t rc_jumps[RC_JUMPS] = {
        {0x78854au,
         0x788720u,
         {0x48, 0x8b, 0x05, 0xa7, 0x13, 0x59, 0x03},
         RC_MINING}, /* mov rax,[rip -> g_Universe] in 0x7884a0 */
        {0xeb0a2cu,
         0xeb0a36u,
         {0x48, 0xb8, 0x2d, 0x7f, 0x95, 0x4c, 0x2d},
         RC_HIGHWAY_SPEED}, /* movabs rax,PCG multiplier in HighwayFlightControlModel::vfunc8; its imm64 ends at the resume */
        {0xeb0f19u,
         0xeb0f22u,
         {0x48, 0x8b, 0x48, 0x08, 0x48, 0x89, 0x4c},
         RC_HIGHWAY_SPEED}, /* vfunc14: mov rcx,[rax+8]; mov [rsp+0x38],rcx (the wobble's state) */
        {0xeb1092u,
         0xeb1099u,
         {0x48, 0x8b, 0x51, 0x08, 0x48, 0x85, 0xd2},
         RC_HIGHWAY_SPEED}, /* vfunc14: mov rdx,[rcx+8]; test rdx,rdx (the bump's seed) */
        {0x8abf2du,
         0x8abf34u,
         {0xff, 0x50, 0x48, 0x84, 0xc0, 0x75, 0x12},
         RC_TRAFFIC_ROWS}, /* 0x8aba40: call [rax+0x48]; test al,al; jne 0x8abf46 */
        {0x8abd6fu,
         0x8abd76u,
         {0x41, 0x0f, 0x28, 0xd4, 0x48, 0x8b, 0xd6},
         RC_TRAFFIC_PASS}, /* 0x8aba40: movaps xmm2,xmm12; mov rdx,rsi (the hook's args) */
        {0xd7fd81u,
         0xd7fd88u,
         {0x48, 0x8b, 0x1d, 0xc0, 0x09, 0xb7, 0x02},
         RC_VIEW_SCENES}, /* FPC walking update 0xd7f8d0: mov rbx,[rip -> g_PhysicsSceneA] */
        {0xd82c72u,
         0xd82c79u,
         {0x48, 0x8b, 0x1d, 0xcf, 0xda, 0xb6, 0x02},
         RC_VIEW_SCENES}, /* FPC placement 0xd828f0: the same (determinism/attention/view_scenes.h) */
        {RCF_ZONE_SECTOR_SITE,
         RCF_ZONE_SECTOR_WALK,
         {0xf7, 0x84, 0x30, 0x1c, 0x01, 0x00, 0x00},
         RC_REGION_SIM}, /* 0xee7290: test [rax+rsi+0x11c],0x10000 (7 of its 11 bytes) */
        {RCF_ZONE_REMOVED_SITE,
         RCF_ZONE_REMOVED_KEEP,
         {0xf7, 0x84, 0x01, 0x1c, 0x01, 0x00, 0x00},
         RC_REGION_SIM}}; /* 0xee7290: test [rcx+rax+0x11c],0x40000 */
#define RC_FPC_FRAME_JUMP 6u /* the first of the two FPC frame jumps (view scenes) */
_Static_assert(RC_CALLS * 0x20u <= RC_THUNKS && RC_THUNKS + RC_THUNK_SITES * RC_THUNK_SIZE <= RC_JUMP_STUBS &&
                       RC_JUMP_STUBS + 0x80u * RC_JUMPS <= RC_STUB_SIZE,
               "the stub page: calls, policy thunks, jump thunks");
