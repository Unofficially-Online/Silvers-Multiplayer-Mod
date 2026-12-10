/* gate.pilot_slot_made (lockstep_pilot_inputs.h pilot_slot_made): a continued game's new player's hull, made in the session,
 * taken by its slot in the respawn's form before the pilot window; every refusal. Included by test_lockstep_gate.c. */
static uint64_t test_psm_find_id;static unsigned char *test_psm_find_object;
static void *test_psm_find(void *map,uint64_t runtime,unsigned kind) {
    (void)map;(void)kind;return runtime==test_psm_find_id?test_psm_find_object:NULL;
}
static void test_pilot_slot_made(void) {
    static pilot_slot kept[PILOT_SLOTS];
    memcpy(kept,pilot_slots,sizeof(kept));
    const unsigned kept_count=pilot_slot_count;const int kept_armed=pilot_armed;const uint64_t kept_start=pilot_start,kept_issued=stats.issued;
    world_identity_entry *const kept_table=world_identities;const LONG64 kept_identities=world_identity_count;const LONG kept_sealed=world_identity_sealed;
    const LONG64 made=pilot_slots_made;
    const uint64_t late3=0x7f4c415445000003ull,late4=0x7f4c415445000004ull;
    memset(pilot_slots,0,sizeof(pilot_slots));
    pilot_slots[0].saved=0x69534;pilot_slots[1].saved=0x3ce11;pilot_slots[2].saved=late3;pilot_slots[3].saved=late4;
    pilot_slot_count=4;pilot_armed=1;pilot_start=40;stats.issued=12;
    world_identities=VirtualAlloc(NULL,sizeof(*world_identities)*WORLD_IDENTITY_CAPACITY,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    assert(world_identities);world_identity_count=0;world_identity_sealed=0;
    assert(world_identity_record(0xa001,0x69534) && world_identity_record(0xa002,0x3ce11));   /* the save's two players' ships */
    /* refused: slot 1, a slot beyond the session, no runtime ID, a slot whose saved ID is a ship of the save */
    assert(!pilot_slot_made(1,0xb003) && !pilot_slot_made(5,0xb003) && !pilot_slot_made(3,0) && !pilot_slot_made(2,0xb003));
    assert(pilot_slots_made==made && !pilot_slots[2].renewed && !pilot_slots[1].renewed);
    /* taken: the respawn's form, the saved placeholder kept as the slot's portable key */
    assert(pilot_slot_made(3,0xb003));
    assert(pilot_slots[2].runtime==0xb003 && pilot_slots[2].reversed && pilot_slots[2].renewed && pilot_slots[2].saved==late3 &&
           !strcmp(pilot_slots[2].why,"made") && pilot_slots_made==made+1);
    assert(!pilot_slot_made(3,0xb013));                         /* once per slot */
    assert(pilot_slots[2].runtime==0xb003);
    /* resolved through the renewed path: no saved identity is asked */
    static _Alignas(16) unsigned char hull[0x300];uint64_t id=0xb003;memcpy(hull+8,&id,8);
    test_psm_find_id=0xb003;test_psm_find_object=hull;
    assert(pilot_resolve(&pilot_slots[2],(pilot_find_fn)test_psm_find,(void*)1,NULL) && pilot_slots[2].object==hull && pilot_slots[2].resolved);
    /* a resolved slot, a seen one, a dead one: refused */
    pilot_slots[3].seen=1;assert(!pilot_slot_made(4,0xb004));pilot_slots[3].seen=0;
    pilot_slots[3].dead=1;assert(!pilot_slot_made(4,0xb004));pilot_slots[3].dead=0;
    /* at or after the window's first tick: refused; before it: taken */
    stats.issued=40;assert(!pilot_slot_made(4,0xb004));
    stats.issued=39;assert(pilot_slot_made(4,0xb004) && pilot_slots[3].runtime==0xb004 && pilot_slots_made==made+2);
    /* not armed: refused */
    pilot_armed=0;memset(&pilot_slots[3],0,sizeof(pilot_slots[3]));pilot_slots[3].saved=late4;assert(!pilot_slot_made(4,0xb004));
    VirtualFree(world_identities,0,MEM_RELEASE);
    world_identities=kept_table;world_identity_count=kept_identities;world_identity_sealed=kept_sealed;
    memcpy(pilot_slots,kept,sizeof(kept));pilot_slot_count=kept_count;pilot_armed=kept_armed;pilot_start=kept_start;stats.issued=kept_issued;
    pilot_slots_made=made;
}
