/* Field RVAs needed by neighbouring modules and the C tests, including static initializers.
 * Keep the literal definitions visible to the build-table scanner. The Rust facts are in x4_needs.rs; while the
 * module is Rust these names are c_api.rs #[c_define] constants (the generated shell defines them). */
#ifndef X4MP_RUST_REGION_CAMERA
#define RCF_MANAGER 0x6cf21e0u
#define RCF_RADII 0x6cf2980u
#define RCF_VIEW_INDEX 0x38f4eb4u
#define RCF_VIEW_INDEX_ALT 0x38f4ee0u
#define RCF_RSIM_SECTOR_SITE 0xeea9c2u
#define RCF_RSIM_CLUSTER_SITE 0xeeaa15u
#define RCF_CACHED_CLUSTER 0x490040u
#define RCF_RSIM_POSITION_SITE 0xeeaa3du
#define RCF_EFFECT_DISTANCE_SITE 0xee096du
#define RCF_QUIET_BOUNDS 0x7694b0u
#define RCF_QUIET_TRANSFORM 0x3dde10u
#define RCF_QUIET_LIST_LOCK 0x3946a30u
#define RCF_ZONE_SECTOR_SITE 0xee799fu
#define RCF_ZONE_SECTOR_WALK 0xee79b0u
#define RCF_ZONE_SECTOR_FOUND 0xee7a6fu
#define RCF_ZONE_SECTOR_NONE 0xee7a13u
#define RCF_ZONE_SECTOR_UNTESTED 0xee7aafu
#define RCF_ZONE_REMOVED_SITE 0xee7df4u
#define RCF_ZONE_REMOVED_KEEP 0xee7e05u
#define RCF_ZONE_REMOVED_SKIP 0xee9f3bu
#define RCF_VECTOR_INSERT 0x0b2a30u
#define RCF_FV_OFFSET_SITE 0xedc629u
#define RCF_CAMERA_OFFSET 0x97a300u
#define RCF_FV_GTR_SITE 0xedc734u
#define RCF_FV_FACTOR 0x2cbe600u
#define RCF_FS_RUN_BLOCK 0xef3133u
#define RCF_FS_RUN_SITE 0xef325eu
#define RCF_FS_REMOVED_SITE 0xef324au
#define RCF_FS_GENERATE_SITE 0xeeb350u
#define RCF_FS_EXCLUDE_SITE 0xee9029u
#define RCF_FS_RETURN_SITE 0xedca2fu
#define RCF_FIELD_REMOVE_OBJECT 0xedc9a0u
#define RCF_SCAN_LOOP 0xee917au
#define RCF_SCAN_SITE 0xee92ffu
#define RCF_SCAN_TAIL 0xee9ddfu
#define RCF_SCAN_FIELD_LOAD 0xee8a0du
#define RCF_REGION_DENSITY 0x768f40u
#define RCF_FALLOFF_CONTAINS 0x96e910u
#define RCF_TUBE_CONTAINS 0x972880u
#define RCF_GROUP_TEST 0x96e800u
#define RCF_SHAPE_CONTAINS 0x5be660u
#define RCF_CAPSULE_TEST 0x971440u
#define RCF_SPHERE_TEST 0x970bd0u
#define RCF_BOX_TEST 0x970170u
#define RCF_FIELD_OFFSET_OWN 0xeda3b0u
#define RCF_FIELD_OFFSET_NONE 0xeda180u
#define RCF_FIELD_OFFSET_FOG 0xeda970u
#define RCF_FIELD_OFFSET_CLOUD 0xedaac0u
#define RCF_FIELD_TRUE 0x09c980u
#define RCF_FIELD_FALSE 0x0b38c0u
#define RCF_REGION_PASS 0xeea8a0u
#define RCF_CACHED_SECTOR 0x0cd350u
#define RCF_CACHED_POSITION 0x9fcc10u
#define RCF_CACHED_PARENTS 0x3d91e0u
#define RCF_EFFECT_FIELD_MOVE 0xee07c0u
#define RCF_CACHED_DISTANCE 0x3e0e70u
#define RCF_EFFECT_NEAR_BLOCK 0xee0a40u
#define RCF_GENERATE 0xee7290u
#define RCF_QUIET_WALK 0xee7368u
#define RCF_ZONE_SECTOR_BLOCK 0xee78d0u
#define RCF_ZONE_REMOVED_BLOCK 0xee7b40u
#define RCF_ACTIVE_PUSH 0xee7d46u
#define RCF_FIELD_MOVE 0xedc540u
#define RCF_GTR 0x3db8a0u
#define RCF_REMOVED_FIELDS 0xef2e90u
#define RCF_FS_GENERATE_LOOP 0xeeb2a0u
#define RCF_FS_EXCLUDE_CALLER 0xee8fc0u
#define RCF_EXCLUDE 0xeed4c0u
#define RCF_RETURN_RECORD 0xeed700u
#define RCF_STORE_NEW 0xeea060u
#define RCF_STORE_UNLOAD 0xeeb530u
#define RCF_ENTRY_FIELD_OUT 0xee66a0u
#define RCF_SCAN_SETUP 0xee908fu
#define RCF_RNG_FLOAT 0x14ddc90u

/* The 9.00 addresses of the fields work (region 'sim', region_sim, field_fill 'views', field_stores): name,
 * RVA in X4.exe 9.00, what is there. The call, jump and pin tables and the code use these names; a port to
 * another X4 build maps each row (and recomputes the pins' hashes). */
#define RC_FA_TABLE(X)                                                                                                                                     \
    X(MANAGER, 0x6cf21e0u,                                                                                                                                 \
      "U::Regions::RegionManager *: its store +0x60 (active list +0xa0..+0xb0, lock +0xc8), Run's state")                                                  \
    X(RADII, 0x6cf2980u, "{begin, end} of the region radius rows (5 floats: value, -, -, radius, chunk)")                                                  \
    X(VIEW_INDEX, 0x38f4eb4u, "g_ComponentViewCacheIndex (the published bank)")                                                                            \
    X(VIEW_INDEX_ALT, 0x38f4ee0u, "g_ComponentViewCacheIndexAlt (the bank of a thread with TLS+0x314 set)")                                                \
    X(REGION_PASS, 0xeea8a0u, "the region pass over one store (RegionManager::Run's)")                                                                     \
    X(RSIM_SECTOR_SITE, 0xeea9c2u, "0xeea8a0: call 0xcd350(the camera's bank parent, &sector, 1)")                                                         \
    X(CACHED_SECTOR, 0x0cd350u, "the cached class-0x58 ancestor, referenced (through 0x3d91e0)")                                                           \
    X(RSIM_CLUSTER_SITE, 0xeeaa15u, "0xeea8a0: call 0x490040(sector, &cluster, 0)")                                                                        \
    X(CACHED_CLUSTER, 0x490040u, "the cached class-0xf ancestor, referenced")                                                                              \
    X(RSIM_POSITION_SITE, 0xeeaa3du, "0xeea8a0: call 0x9fcc10(-, &position, cluster)")                                                                     \
    X(CACHED_POSITION, 0x9fcc10u, "the camera's cached position in a cluster")                                                                             \
    X(CACHED_PARENTS, 0x3d91e0u, "the cached ancestor walk (object +0xe0 + bank * 0x80)")                                                                  \
    X(EFFECT_FIELD_MOVE, 0xee07c0u, "U::Regions::EffectField::vfunc10 (Region::Move)")                                                                     \
    X(EFFECT_DISTANCE_SITE, 0xee096du, "0xee07c0: call 0x3e0e70(player, &point, region, 1, -, 0.0)")                                                       \
    X(CACHED_DISTANCE, 0x3e0e70u, "GetCachedDistanceSqTo")                                                                                                 \
    X(EFFECT_NEAR_BLOCK, 0xee0a40u,                                                                                                                        \
      "0xee07c0's near branch with rbx = the sector: 0x3dde10(-, -, rbx), FindZoneAt(rbx), CreateTempZone(rbx); rbx reloaded at 0xee0d59 (pinned, 0x320)") \
    X(GENERATE, 0xee7290u, "an entry's generation (0xeea8a0 per entry)")                                                                                   \
    X(QUIET_WALK, 0xee7368u,                                                                                                                               \
      "0xee7290 from its work list's reset through its walk of the cluster's regions to the test of the list (pinned, 0x547)")                             \
    X(QUIET_BOUNDS, 0x7694b0u,                                                                                                                             \
      "a region's slot 0x1498: its bounds (half sizes, centre at +0x10) or the shared empty ones (pinned, 0x1b)")                                          \
    X(QUIET_TRANSFORM, 0x3dde10u,                                                                                                                          \
      "the transform of an object from its published cache: (object, &out, NULL, 0)")                                                                      \
    X(QUIET_LIST_LOCK, 0x3946a30u, "the lock of the regions' field lists (+0x288)")                                                                        \
    X(ZONE_SECTOR_BLOCK, 0xee78d0u,                                                                                                                        \
      "0xee7290 from the entry's zone load (+0x8e0) to the sector test's end (pinned, 0x220)")                                                             \
    X(ZONE_SECTOR_SITE, 0xee799fu,                                                                                                                         \
      "0xee7290: test [rax+rsi+0x11c], 0x10000 (the cell zone's published cache)")                                                                         \
    X(ZONE_SECTOR_WALK, 0xee79b0u, "0xee7290: its cached parents walk to the class-0x58 ancestor")                                                         \
    X(ZONE_SECTOR_FOUND, 0xee7a6fu, "0xee7290: the walk found a sector (rbx)")                                                                             \
    X(ZONE_SECTOR_NONE, 0xee7a13u, "0xee7290: the walk found none")                                                                                        \
    X(ZONE_SECTOR_UNTESTED, 0xee7aafu,                                                                                                                     \
      "0xee7290: no zone, or its cache not published: the entry kept untested")                                                                            \
    X(ZONE_REMOVED_BLOCK, 0xee7b40u,                                                                                                                       \
      "0xee7290 from the holder cluster's load to the removed test's end (pinned, 0x2d0)")                                                                 \
    X(ZONE_REMOVED_SITE, 0xee7df4u,                                                                                                                        \
      "0xee7290: test [rcx+rax+0x11c], 0x40000 (a tested zone removed in its published cache)")                                                            \
    X(ZONE_REMOVED_KEEP, 0xee7e05u, "0xee7290: the entry's generation goes on")                                                                            \
    X(ZONE_REMOVED_SKIP, 0xee9f3bu, "0xee7290: the entry left without generation (pinned, 0x30)")                                                          \
    X(ACTIVE_PUSH, 0xee7d46u,                                                                                                                              \
      "0xee7290: an entry that got its zone onto the manager's active list (pinned, 0x60)")                                                                \
    X(VECTOR_INSERT, 0x0b2a30u, "a std::vector<void *> insert at a position (the growth X4's push calls)")                                                 \
    X(FIELD_MOVE, 0xedc540u, "U::Regions::Field::vfunc10 (Region::Move)")                                                                                  \
    X(FV_OFFSET_SITE, 0xedc629u, "0xedc540: call Camera::GetOffset 0x97a300(camera, &offset, time, zone)")                                                 \
    X(CAMERA_OFFSET, 0x97a300u, "Camera::GetOffset")                                                                                                       \
    X(FV_GTR_SITE, 0xedc734u,                                                                                                                              \
      "0xedc540: call 0x3db8a0(object, &out, time, zone, 0), the stub takes the field (mov r8, rsi)")                                                      \
    X(GTR, 0x3db8a0u, "U::Component::GetTransformRelativeTo")                                                                                              \
    X(FV_FACTOR, 0x2cbe600u, "the 1.0201 Field::vfunc10 multiplies the radius' square by")                                                                 \
    X(FS_RUN_BLOCK, 0xef3133u, "RegionManager::Run's pass block (pinned, 0x152)")                                                                          \
    X(FS_RUN_SITE, 0xef325eu, "RegionManager::Run: call 0xeea8a0(manager+0x60)")                                                                           \
    X(FS_REMOVED_SITE, 0xef324au, "RegionManager::Run: call 0xef2e90(manager), the removed fields")                                                        \
    X(REMOVED_FIELDS, 0xef2e90u, "the removed fields' pass")                                                                                               \
    X(FS_GENERATE_SITE, 0xeeb350u,                                                                                                                         \
      "0xeea8a0: call 0xee7290(entry, &centre, &list, sector, &regions, size, flag)")                                                                      \
    X(FS_GENERATE_LOOP, 0xeeb2a0u, "0xeea8a0's entry loop (pinned, 0xc0)")                                                                                 \
    X(FS_EXCLUDE_SITE, 0xee9029u,                                                                                                                          \
      "0xee7290: call 0xeed4c0(store, a, b, c, size, &position, d), a big object's exclusion")                                                             \
    X(FS_EXCLUDE_CALLER, 0xee8fc0u, "0xee7290 around that call (pinned, 0x80)")                                                                            \
    X(EXCLUDE, 0xeed4c0u, "the exclusion of the smaller levels' cells")                                                                                    \
    X(FS_RETURN_SITE, 0xedca2fu, "0xedc9a0: call 0xeed700(store, field, object, cluster)")                                                                 \
    X(FIELD_REMOVE_OBJECT, 0xedc9a0u, "a field's object removal")                                                                                          \
    X(RETURN_RECORD, 0xeed700u, "an object's record back into the store cell holding it")                                                                  \
    X(STORE_NEW, 0xeea060u, "a store's construction (0x90 bytes)")                                                                                         \
    X(STORE_UNLOAD, 0xeeb530u, "a store's unload: its entries reset, then its active list (+0x40) emptied")                                                \
    X(ENTRY_FIELD_OUT, 0xee66a0u, "an entry's removal of one field")                                                                                       \
    X(SCAN_SETUP, 0xee908fu,                                                                                                                               \
      "0xee7290: the cell's centre and half extents into the candidate loop's registers and frame (pinned, 0xa1)")                                         \
    X(SCAN_LOOP, 0xee917au,                                                                                                                                \
      "0xee7290's candidate loop from its counter's reset through the density test (pinned, 0x1be)")                                                       \
    X(SCAN_SITE, 0xee92ffu,                                                                                                                                \
      "0xee7290: call 0x768f40(region, &position), the stub takes the frame and the field (mov r8, rsp; mov r9, r13)")                                     \
    X(SCAN_TAIL, 0xee9ddfu,                                                                                                                                \
      "0xee7290: the loop's tail (the counter's step, the registers' reload, the chain state; pinned, 0x36)")                                              \
    X(SCAN_FIELD_LOAD, 0xee8a0du,                                                                                                                          \
      "0xee7290: the draws' range 2.0 into xmm12, the field from [rbp-0x20] into r13 (pinned, 0xd)")                                                       \
    X(REGION_DENSITY, 0x768f40u,                                                                                                                           \
      "a region's density at a position: 1 without boundaries, 0 outside them, else the falloff")                                                          \
    X(FALLOFF_CONTAINS, 0x96e910u,                                                                                                                         \
      "the boundaries' containment: in an excluding one 0, in an including one 1, else 0")                                                                 \
    X(TUBE_CONTAINS, 0x972880u,                                                                                                                            \
      "SplineTubeBoundary slot 6: the box around its spline (+0x128), inside it its group of capsules (+0x70)")                                            \
    X(GROUP_TEST, 0x96e800u,                                                                                                                               \
      "a tube's group of capsules, slot 1: in an excluding shape 0, in an including one 1, else 0 (pinned, 0x103)")                                        \
    X(SHAPE_CONTAINS, 0x5be660u,                                                                                                                           \
      "slot 6 of the cylinder, sphere and box boundaries: the shape at +8, its slot 1")                                                                    \
    X(CAPSULE_TEST, 0x971440u, "a capsule shape's slot 1: a +8, b +0x18, radius +0x28")                                                                    \
    X(SPHERE_TEST, 0x970bd0u, "a sphere shape's slot 1: centre +8, radius +0x18")                                                                          \
    X(BOX_TEST, 0x970170u, "a box shape's slot 1")                                                                                                         \
    X(RNG_FLOAT, 0x14ddc90u,                                                                                                                               \
      "Random::FloatState(&state, range): one step of the state, (float)(u32)state * 2^-32 * range")                                                       \
    X(FIELD_OFFSET_OWN, 0xeda3b0u, "a field's slot 20 (its offset): the object fields' own (+0x1170)")                                                     \
    X(FIELD_OFFSET_NONE, 0xeda180u, "a field's slot 20: the shared zero offset")                                                                           \
    X(FIELD_OFFSET_FOG, 0xeda970u, "a field's slot 20: the volumetric fog field's own (+0x1190)")                                                          \
    X(FIELD_OFFSET_CLOUD, 0xedaac0u, "a field's slot 20: the volumetric cloud field's own (+0x11a0)")                                                      \
    X(FIELD_TRUE, 0x09c980u, "a field's slot 27 (candidates near an arrival left out): yes")                                                               \
    X(FIELD_FALSE, 0x0b38c0u, "a field's slot 27: no")
#define RC_FA_ROW(name, rva, what) {#name, rva, what},
static const rc_field_address_t rc_field_addresses[] = {RC_FA_TABLE(RC_FA_ROW)};
#endif
