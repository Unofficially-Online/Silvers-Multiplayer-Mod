/* lockstep_local_audio.h on synthetic memory (the music system, the sound start, the take and X4's walk helpers are
 * substituted; the pins, sites and facts are checked against the image below and live). */
static unsigned test_laud_music_calls;static uint32_t test_laud_music_mode;static uint64_t test_laud_music_id;static void *test_laud_music_state;
static void test_laud_music(void *state,uint32_t mode,const uint64_t *hash) {
    ++test_laud_music_calls;test_laud_music_state=state;test_laud_music_mode=mode;test_laud_music_id=hash?*hash:0;
}
static unsigned test_laud_thread_on;
static unsigned test_laud_thread(void) {return test_laud_thread_on;}
static unsigned test_laud_sounds;static uint64_t test_laud_sound_args[15];
static uint64_t test_laud_sound(void *a1,void *a2,void *a3,uint64_t a4,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8,uint64_t a9,uint64_t a10,
                                uint64_t a11,uint64_t a12,uint64_t a13,uint64_t a14,uint64_t a15) {
    ++test_laud_sounds;
    const uint64_t args[15]={(uint64_t)(uintptr_t)a1,a2?*(const uint64_t*)a2:0,(uint64_t)(uintptr_t)a3,a4,a5,a6,a7,a8,a9,a10,a11,a12,a13,a14,a15};
    memcpy(test_laud_sound_args,args,sizeof(args));return 7;
}
static void *test_laud_p1_ship;
static void **test_laud_player_ship(void *unused,void **out) {(void)unused;*out=test_laud_p1_ship;return out;}
static unsigned test_laud_takes;static void *test_laud_take_drop,*test_laud_take_collector;
static void *test_laud_take(void *drop,void *collector) {++test_laud_takes;test_laud_take_drop=drop;test_laud_take_collector=collector;return drop;}
/* The walk: objects of 0x80 bytes, a vtable word at +0, +0x60 the macro, +0x70 the parent. */
static unsigned char test_laud_objects[6][0x80],test_laud_data[0x400];
static const void *test_laud_space,*test_laud_fault_at;
static unsigned char test_laud_is_class(const void *object,uint32_t class_id) {
    if(object==test_laud_fault_at) return *(volatile unsigned char*)(uintptr_t)8;   /* an access violation */
    return class_id==LAUD_SPACE_CLASS && (object==test_laud_objects[4] || object==test_laud_objects[5]);
}
static unsigned char test_laud_has_music(const void *filter,const void *object) {(void)filter;return object==test_laud_space;}
static const unsigned char *test_laud_space_data(const void *macro) {return macro==(const void*)test_laud_objects?test_laud_data:NULL;}
static void test_local_audio(void) {
    const uint32_t active_was=stats.active,slot_was=stats.slot;const unsigned scope_was=pstk_scope_slot;const LONG open_was=pres_open;
    unsigned char *const base_was=pnat_base;const pslot_slot slot2_was=pslots[2];
    const int on_was=laud_on,installed_was=laud_installed;unsigned char *const page_was=laud_page;
    laud_reset();laud_page=NULL;laud_on=1;laud_installed=1;laud_thread_test=test_laud_thread;test_laud_thread_on=1;
    memset(&laud_fn,0,sizeof(laud_fn));laud_fn.music=test_laud_music;laud_fn.sound=test_laud_sound;laud_fn.player_ship=test_laud_player_ship;
    laud_take_test=test_laud_take;
    stats.active=1;pstk_scope_slot=0;InterlockedExchange(&pres_open,0);
    /* X4's id of "collect_drop" (FNV-1 constants over 64 bits, as 0x3cbcdd..0x3cbd57) */
    assert(laud_collect_id()==0xb0ec35c23614cae3ull);
    /* ---- the music filter ---- */
    const uintptr_t move=(uintptr_t)(X4B(pnat_base,0x711f20u)),space=(uintptr_t)(X4B(pnat_base,0x703e43u)),combat=(uintptr_t)(X4B(pnat_base,0x70da03u));
    const uintptr_t md=(uintptr_t)(X4B(pnat_base,0xc1dc3cu)),ui=(uintptr_t)(X4B(pnat_base,0x1bc33fu));
    /* Client 1: player 1's ambience, cluster and combat calls reach its music; a slot 2 scope's (P_2's Move) do not; the
     * UI's and MD's pass as they came. */
    stats.slot=1;
    assert(laud_music_keep(move) && laud_music_keep(space) && laud_music_keep(combat) && laud_own==3);
    pstk_scope_slot=2;assert(!laud_music_keep(move) && !laud_music_keep(combat) && laud_dropped==2);
    assert(laud_music_keep(md) && laud_music_keep(ui) && laud_other==2);pstk_scope_slot=0;
    /* Client 2: player 1's are dropped, its own slot's scope passes, another slot's scope is dropped, its presentation
     * scope is its own; off the frame thread nothing is judged; off: everything passes. */
    stats.slot=2;
    assert(!laud_music_keep(move) && !laud_music_keep(space) && laud_dropped==4);
    pstk_scope_slot=2;assert(laud_music_keep(move) && laud_own==4);
    pstk_scope_slot=3;assert(!laud_music_keep(move) && laud_dropped==5);pstk_scope_slot=0;
    InterlockedExchange(&pres_open,1);assert(laud_music_keep(space) && laud_own==5);InterlockedExchange(&pres_open,0);
    test_laud_thread_on=0;assert(laud_music_keep(move) && laud_other==3);test_laud_thread_on=1;
    assert(laud_music_keep(ui) && laud_other==4);
    laud_on=0;assert(laud_music_keep(move));laud_on=1;stats.active=0;assert(laud_music_keep(move));stats.active=1;
    assert(laud_calls==16 && laud_own==5 && laud_dropped==5 && laud_other==4);
    /* The entry: called from here (no Player site) the call reaches X4's function with its arguments. */
    {uint64_t id=0x1234;int state;test_laud_music_calls=0;laud_music_entry(&state,5,&id);
     assert(test_laud_music_calls==1 && test_laud_music_state==&state && test_laud_music_mode==5 && test_laud_music_id==0x1234);}
    /* ---- slot k's space music (frame thread, client k >= 2) ---- */
    for(unsigned i=0;i<6;i++) {memset(test_laud_objects[i],0,0x80);void *vt=test_laud_objects;memcpy(test_laud_objects[i],&vt,8);}
    for(unsigned i=0;i+1<6;i++) {void *parent=test_laud_objects[i+1];memcpy(test_laud_objects[i]+0x70,&parent,8);}
    {void *macro=test_laud_objects;memcpy(test_laud_objects[4]+0x60,&macro,8);memcpy(test_laud_objects[5]+0x60,&macro,8);}
    laud_fn.is_class=test_laud_is_class;laud_fn.has_music=test_laud_has_music;laud_fn.space_data=test_laud_space_data;
    void *music_state=(void*)test_laud_data;laud_fn.music_state=&music_state;
    uint64_t id=0xabcdef01ull;memcpy(test_laud_data+LAUD_SPACE_MUSIC,&id,8);
    test_laud_space=test_laud_objects[5];   /* the first class 0x57 parent (4) has no music: the walk goes on to 5 */
    pslots[2].player=test_laud_objects[0];stats.slot=2;test_laud_music_calls=0;
    assert(laud_space_music(test_laud_objects[0])==id && laud_space_music(test_laud_objects[5])==id);
    laud_frame();assert(test_laud_music_calls==1 && test_laud_music_mode==LAUD_MODE_SPACE && test_laud_music_id==id &&
                        test_laud_music_state==music_state && laud_spaces==1 && laud_last==id);
    laud_frame();assert(test_laud_music_calls==1);                     /* unchanged: nothing */
    test_laud_space=test_laud_objects[4];id=0x55aa;memcpy(test_laud_data+LAUD_SPACE_MUSIC,&id,8);
    laud_frame();assert(test_laud_music_calls==2 && test_laud_music_id==0x55aa && laud_spaces==2);
    id=LAUD_EMPTY;memcpy(test_laud_data+LAUD_SPACE_MUSIC,&id,8);
    laud_frame();assert(test_laud_music_calls==2 && laud_last==0x55aa);   /* a space without music: as X4, no call */
    test_laud_space=NULL;laud_frame();assert(test_laud_music_calls==2);  /* no music anywhere up the tree */
    id=0x77;memcpy(test_laud_data+LAUD_SPACE_MUSIC,&id,8);test_laud_space=test_laud_objects[5];
    stats.slot=1;laud_frame();assert(test_laud_music_calls==2);           /* client 1: X4's own event */
    stats.slot=2;pslots[2].player=NULL;laud_frame();assert(test_laud_music_calls==2);
    pslots[2].player=test_laud_objects[0];laud_on=0;laud_frame();assert(test_laud_music_calls==2);laud_on=1;
    /* A fault in the walk ends the walk on this client. */
    test_laud_fault_at=test_laud_objects[2];laud_frame();
    assert(test_laud_music_calls==2 && laud_walk_faults==1 && laud_walk_off && !strcmp(laud_why,"walk_fault"));
    test_laud_fault_at=NULL;laud_frame();assert(test_laud_music_calls==2);laud_walk_off=0;laud_why="-";
    laud_frame();assert(test_laud_music_calls==3 && test_laud_music_id==0x77);
    /* ---- the collect sound ---- */
    unsigned char p1_ship[16],own_ship[16],drop[16];test_laud_p1_ship=p1_ship;
    void *manager=(void*)drop;laud_fn.sound_manager=&manager;laud_fn.sound_none=p1_ship+1;
    const uint64_t minus_one=0xbff0000000000000ull;uint64_t sid=laud_collect_id();
    /* X4's branch (the collector is X4's player's ship): client 1 plays it with X4's arguments, client 2 does not, a scope's
     * slot's client does. */
    stats.slot=1;test_laud_sounds=0;
    assert(laud_collect_sound(manager,&sid,p1_ship+1,0,0,0,0,0,0,0,0,minus_one,9,0,0)==7 && test_laud_sounds==1 &&
           test_laud_sound_args[1]==sid && test_laud_sound_args[11]==minus_one && test_laud_sound_args[12]==9 && laud_collect_p1==1);
    stats.slot=2;assert(!laud_collect_sound(manager,&sid,p1_ship+1,0,0,0,0,0,0,0,0,minus_one,9,0,0) && test_laud_sounds==1 && laud_collect_dropped==1);
    pstk_scope_slot=2;assert(laud_collect_sound(manager,&sid,p1_ship+1,0,0,0,0,0,0,0,0,minus_one,9,0,0)==7 && test_laud_sounds==2);
    stats.slot=1;assert(!laud_collect_sound(manager,&sid,p1_ship+1,0,0,0,0,0,0,0,0,minus_one,9,0,0) && laud_collect_dropped==2);
    pstk_scope_slot=0;
    /* The take: on client 2 its own seated ship's pick-up plays the sound (X4's arguments), then X4's take runs; player 1's
     * ship, another ship, client 1, a scope, an unseated slot: the take alone. */
    pslots[2].seated=1;pslots[2].ship=own_ship;stats.slot=2;test_laud_sounds=0;test_laud_takes=0;memset(test_laud_sound_args,0,sizeof(test_laud_sound_args));
    assert(laud_collect_take(drop,own_ship)==drop && test_laud_takes==1 && test_laud_take_collector==own_ship && test_laud_sounds==1 && laud_collect_own==1);
    assert(test_laud_sound_args[0]==(uint64_t)(uintptr_t)manager && test_laud_sound_args[1]==sid && test_laud_sound_args[2]==(uint64_t)(uintptr_t)(p1_ship+1) &&
           test_laud_sound_args[11]==minus_one && test_laud_sound_args[12]==9 && !test_laud_sound_args[3] && !test_laud_sound_args[14]);
    laud_collect_take(drop,p1_ship);laud_collect_take(drop,drop);assert(test_laud_takes==3 && test_laud_sounds==1);
    test_laud_p1_ship=own_ship;laud_collect_take(drop,own_ship);assert(test_laud_takes==4 && test_laud_sounds==1);test_laud_p1_ship=p1_ship;
    stats.slot=1;laud_collect_take(drop,own_ship);stats.slot=2;
    pstk_scope_slot=2;laud_collect_take(drop,own_ship);pstk_scope_slot=0;
    pslots[2].seated=0;laud_collect_take(drop,own_ship);pslots[2].seated=1;
    laud_on=0;laud_collect_take(drop,own_ship);laud_on=1;
    assert(test_laud_takes==8 && test_laud_sounds==1 && laud_collect_own==1);
    {char row[320];assert(laud_status(row,sizeof(row)) && strstr(row,"installed=1 on=1 music=17/5/5/5 spaces=3/77 walk_faults=1 collect=2/2/1 "));}
    /* Arming refuses a late call. */
    {laud_installed=0;const uint64_t issued=stats.issued;stats.issued=5;assert(!laud_arm() && !strcmp(laud_why,"late"));stats.issued=issued;}
    laud_take_test=NULL;laud_thread_test=NULL;memset(&laud_fn,0,sizeof(laud_fn));laud_reset();
    laud_on=on_was;laud_installed=installed_was;laud_page=page_was;laud_why="-";
    stats.active=active_was;stats.slot=slot_was;pstk_scope_slot=scope_was;InterlockedExchange(&pres_open,open_was);pnat_base=base_was;pslots[2]=slot2_was;
    puts("local audio: a Player site's music call reaches the music only on the client of the slot it is about (slot 1 outside "
         "a scope, the scope's slot, the presentation scope's own), UI/MD/XSfx calls pass; slot k's space music is X4's walk "
         "from P_k, sent once per change, none on client 1, a fault ends the walk; the collect sound is the collector's "
         "client's (X4's branch dropped elsewhere, the same sound before the take on slot k's client) PASS");
}
/* ---- the attack alert ----
 * Synthetic players (only +0x69a8, the alert's cooldown, is read), ships and an attacker; X4's listener U::Player::vfunc342
 * stood in by test_laud_alert, which does what the image does (source == this; now past the cooldown: the alert's start
 * through the stub's handler with X4's arguments, then the cooldown = now + 5 s; else nothing). */
#define TEST_LAUD_PLAYER_SIZE 0x6a00u
static unsigned char test_laud_players[PILOT_SLOTS+1][TEST_LAUD_PLAYER_SIZE];   /* [1]: player 1's object, [k]: P_k */
static unsigned char test_laud_ships[PILOT_SLOTS+1][16],test_laud_enemy[16],test_laud_npc[16];
static void *test_laud_pilot_of[PILOT_SLOTS+1];   /* GetPilot's answer for test_laud_ships[k] */
static double test_laud_now_value;static int test_laud_now_ok=1;
static int test_laud_now(double *now) {*now=test_laud_now_value;return test_laud_now_ok;}
static void **test_laud_pilot(const void *object,void **out) {
    *out=NULL;
    for(unsigned k=1;k<=PILOT_SLOTS;k++) if(object==test_laud_ships[k]) *out=test_laud_pilot_of[k];
    if(object==test_laud_enemy) *out=test_laud_npc;
    return out;
}
static unsigned test_laud_events,test_laud_alerts;static void *test_laud_event_args[3];
static void *test_laud_event(void *event,void *attacker,void *target) {
    ++test_laud_events;test_laud_event_args[0]=event;test_laud_event_args[1]=attacker;test_laud_event_args[2]=target;return event;
}
static int test_laud_alert_fault;
static void test_laud_alert(void *player,void *source,double now) {
    ++test_laud_alerts;
    if(source!=player) return;
    double cooldown;memcpy(&cooldown,(unsigned char*)player+LAUD_ALERT_COOLDOWN,8);
    if(!(now>cooldown)) return;
    uint64_t id=0x25,minus_one;const double m=-1.0;memcpy(&minus_one,&m,8);
    laud_alert_sound((void*)test_laud_enemy,&id,(void*)test_laud_npc,player,0,0,0,0,0,0,0,minus_one,0x51,0,0);
    if(test_laud_alert_fault) *(volatile unsigned char*)(uintptr_t)8=1;   /* an access violation inside X4's listener */
    cooldown=now+5.0;memcpy((unsigned char*)player+LAUD_ALERT_COOLDOWN,&cooldown,8);
}
static double test_laud_cooldown(unsigned k) {double v;memcpy(&v,test_laud_players[k]+LAUD_ALERT_COOLDOWN,8);return v;}
static void test_laud_set_cooldown(unsigned k,double v) {memcpy(test_laud_players[k]+LAUD_ALERT_COOLDOWN,&v,8);}
static void test_local_audio_alert(void) {
    const uint32_t active_was=stats.active,slot_was=stats.slot;const unsigned scope_was=pstk_scope_slot;
    unsigned char *const p1_was=pslot_p1;static pslot_slot slots_was[PILOT_SLOTS+1];memcpy(slots_was,pslots,sizeof(pslots));
    const int on_was=laud_on,alert_was=laud_alert_on;
    laud_reset();laud_on=1;laud_alert_on=1;stats.active=1;pstk_scope_slot=0;
    memset(&laud_fn,0,sizeof(laud_fn));laud_fn.sound=test_laud_sound;laud_fn.alert=test_laud_alert;laud_fn.event=test_laud_event;
    laud_fn.pilot=test_laud_pilot;laud_now_test=test_laud_now;
    memset(test_laud_players,0,sizeof(test_laud_players));memset(test_laud_pilot_of,0,sizeof(test_laud_pilot_of));
    pslot_p1=test_laud_players[1];test_laud_pilot_of[1]=test_laud_players[1];   /* player 1's ship: X4's player in its post */
    for(unsigned k=2;k<=PILOT_SLOTS;k++) {
        memset(&pslots[k],0,sizeof(pslots[k]));pslots[k].player=test_laud_players[k];pslots[k].ship=test_laud_ships[k];pslots[k].seated=1;
        test_laud_pilot_of[k]=test_laud_npc;   /* slot k's ship outside its scope: the hull's NPC in the posts, not P_k */
    }
    uint64_t id=0x25,minus_one;const double m=-1.0;memcpy(&minus_one,&m,8);
    /* ---- the alert's call (X4's vfunc342 for one player): only on that player's client ---- */
    for(unsigned n=1;n<=PILOT_SLOTS;n+=(n==1?2u:PILOT_SLOTS-3u)) {   /* clients of slots 1, 3 and 8 */
        stats.slot=n;
        for(unsigned k=1;k<=PILOT_SLOTS;k+=(k==1?2u:PILOT_SLOTS-3u)) {
            test_laud_sounds=0;memset(test_laud_sound_args,0xff,sizeof(test_laud_sound_args));
            const uint64_t got=laud_alert_sound((void*)test_laud_enemy,&id,(void*)test_laud_npc,test_laud_players[k],0,0,0,0,0,0,0,minus_one,0x51,0,0);
            if(k==n) assert(got==7 && test_laud_sounds==1 && test_laud_sound_args[0]==(uint64_t)(uintptr_t)test_laud_enemy && test_laud_sound_args[1]==0x25 &&
                            test_laud_sound_args[2]==(uint64_t)(uintptr_t)test_laud_npc && test_laud_sound_args[3]==0 &&   /* X4's emitter: none */
                            test_laud_sound_args[11]==minus_one && test_laud_sound_args[12]==0x51 && !test_laud_sound_args[14]);
            else assert(!got && !test_laud_sounds);
        }
    }
    assert(laud_alert_own==3 && laud_alert_dropped==6 && !laud_alert_other);
    /* an object of nobody's: as it came; switched off or no session: as it came */
    stats.slot=3;test_laud_sounds=0;
    laud_alert_sound(NULL,&id,NULL,test_laud_npc,0,0,0,0,0,0,0,0,0,0,0);assert(test_laud_sounds==1 && laud_alert_other==1);
    laud_on=0;laud_alert_sound(NULL,&id,NULL,test_laud_players[1],0,0,0,0,0,0,0,0,0,0,0);laud_on=1;
    stats.active=0;laud_alert_sound(NULL,&id,NULL,test_laud_players[1],0,0,0,0,0,0,0,0,0,0,0);stats.active=1;
    assert(test_laud_sounds==3 && laud_alert_dropped==6);
    laud_reset();
    /* ---- start_attack on a player 2..N's ship: X4's listener for P_k on client k only, its cooldown this client's ---- */
    for(unsigned k=3;k<=PILOT_SLOTS;k+=PILOT_SLOTS-3u) {
        const unsigned other=k==3?PILOT_SLOTS:3u;
        laud_reset();test_laud_events=test_laud_alerts=test_laud_sounds=0;
        for(unsigned j=1;j<=PILOT_SLOTS;j++) test_laud_set_cooldown(j,1234.0);   /* X4's own value in every player object */
        unsigned char event[0x28];
        /* client k: the enemy attacks slot k's ship */
        stats.slot=k;test_laud_now_value=100.0;
        assert(laud_attack_event(event,test_laud_enemy,test_laud_ships[k])==event && test_laud_events==1 && test_laud_event_args[0]==event &&
               test_laud_event_args[1]==test_laud_enemy && test_laud_event_args[2]==test_laud_ships[k]);
        assert(test_laud_alerts==1 && test_laud_sounds==1 && laud_alert_own==1 && laud_alert_runs==1);
        assert(test_laud_cooldown(k)==1234.0 && laud_alert_next[k]==105.0);           /* P_k as before; this client's 105 */
        /* within the cooldown: X4's listener runs, no alert; past it: the alert again */
        test_laud_now_value=103.0;laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);
        assert(test_laud_alerts==2 && test_laud_sounds==1 && laud_alert_next[k]==105.0 && test_laud_cooldown(k)==1234.0);
        test_laud_now_value=105.5;laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);
        assert(test_laud_alerts==3 && test_laud_sounds==2 && laud_alert_next[k]==110.5 && laud_alert_runs==3);
        /* slot k's ship attacks (the attacker's post): its player's too, once when it is both */
        test_laud_now_value=200.0;laud_attack_event(event,test_laud_ships[k],test_laud_enemy);
        assert(test_laud_alerts==4 && test_laud_sounds==3);
        test_laud_now_value=300.0;laud_attack_event(event,test_laud_ships[k],test_laud_ships[k]);
        assert(test_laud_alerts==5 && test_laud_sounds==4);
        /* another slot's ship, player 1's ship, two enemies: nothing on client k */
        test_laud_now_value=400.0;
        laud_attack_event(event,test_laud_enemy,test_laud_ships[other]);laud_attack_event(event,test_laud_enemy,test_laud_ships[1]);
        laud_attack_event(event,test_laud_enemy,test_laud_npc);
        assert(test_laud_alerts==5 && test_laud_sounds==4 && test_laud_events==8);
        /* inside slot k's scope X4 has P_k in the pilot post and tells it itself: no second listener call */
        test_laud_pilot_of[k]=test_laud_players[k];laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);
        assert(test_laud_alerts==5 && laud_alert_x4==1);test_laud_pilot_of[k]=test_laud_npc;
        /* not seated, switched off, no session, no time: nothing (X4's constructor always) */
        pslots[k].seated=0;laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);pslots[k].seated=1;
        laud_alert_on=0;laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);laud_alert_on=1;
        laud_on=0;laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);laud_on=1;
        stats.active=0;laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);stats.active=1;
        test_laud_now_ok=0;laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);test_laud_now_ok=1;
        assert(test_laud_alerts==5 && test_laud_events==14 && laud_alert_runs==5);
        /* client 1 and the other slot's client: slot k's ship attacked there tells nobody (and plays nothing) */
        stats.slot=1;laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);
        stats.slot=other;laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);
        assert(test_laud_alerts==5 && test_laud_sounds==4);
        /* X4's listener raises: P_k's field is X4's again, the cooldown not taken */
        stats.slot=k;test_laud_now_value=500.0;test_laud_alert_fault=1;int raised=0;
        __try {laud_attack_event(event,test_laud_enemy,test_laud_ships[k]);}
        __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {raised=1;}
        test_laud_alert_fault=0;
        assert(raised && test_laud_cooldown(k)==1234.0 && laud_alert_next[k]==300.0+5.0);
        for(unsigned j=1;j<=PILOT_SLOTS;j++) assert(test_laud_cooldown(j)==1234.0);   /* every player object as X4 left it */
    }
    {char row[320];stats.slot=3;assert(laud_status(row,sizeof(row)) && strstr(row," alert=1/"));}
    laud_now_test=NULL;memset(&laud_fn,0,sizeof(laud_fn));laud_reset();
    laud_on=on_was;laud_alert_on=alert_was;stats.active=active_was;stats.slot=slot_was;pstk_scope_slot=scope_was;
    pslot_p1=p1_was;memcpy(pslots,slots_was,sizeof(pslots));
    puts("local audio alert: X4's attack alert for a player starts only on that player's client (clients of slots 1, 3 and 8, "
         "each player's alert; an object of nobody's, off or no session as it came; X4's emitter 0 passed on); start_attack "
         "on slot k's ship (target or attacker; k = 3, 8) runs X4's listener for P_k on client k only, with this client's "
         "own cooldown and P_k's field back as X4 left it (also when the listener raises), none where X4 tells P_k itself, "
         "for another slot's or player 1's ship, unseated, off, no session or no time PASS");
}
/* The pins on the image (mapped and relocated, either build): the music call, its Player sites, Collectable::vfunc539
 * and its two sites, the walk's helpers, the collect id's text, set_ambient_sound_state's one global. */
static void test_local_audio_native_image(const char *path) {
    unsigned char *const prior=image;image=test_pmath_map(path);
    assert(laud_pins() && laud_fn.music==(laud_music_fn)(void*)(X4P(LAUD_MUSIC)) && laud_fn.sound==(laud_sound_fn)(void*)(X4P(PRES_SOURCE)));
    for(unsigned i=0;i<LAUD_PLAYER_SITES;i++) {
        int32_t rel;memcpy(&rel,X4P(laud_player_sites[i]-5u)+1,4);assert(X4REL(laud_player_sites[i],rel)==LAUD_MUSIC);
        /* each site loads the music state (mov r64,[rip+d] to 0x6cf2218) within the 0x48 bytes before its call */
        int state=0;
        for(unsigned back=1;back<=0x48 && !state;back++) {
            const unsigned char *p=X4P(laud_player_sites[i]-5u-back);int32_t d;
            if((p[0]==0x48 || p[0]==0x4c) && p[1]==0x8b && (p[2]&0xc7)==0x05) {memcpy(&d,p+3,4);state=X4REL(laud_player_sites[i]-5u-back+7u,d)==LAUD_MUSIC_STATE;}
        }
        assert(state);
    }
    /* the cluster walk of vfunc113: IsClass 0x57, the music filter's slot 3, the data lookup, +0x328, mode 2 */
    assert(!memcmp(X4P(0x703dd0u),"\x48\x8b\x03\xba\x57\x00\x00\x00\x48\x8b\xcb\xff\x90\xe8\x11\x00\x00",17));
    {int32_t d;memcpy(&d,X4P(0x703decu)+3,4);assert(!memcmp(X4P(0x703decu),"\x48\x8d\x0d",3) && X4REL(0x703df3u,d)==LAUD_SPACE_FILTER);}
    assert(!memcmp(X4P(0x703df6u),"\xff\x50\x18",3) && !memcmp(X4P(0x703e08u),"\x48\x8b\x4b\x60",4));
    {int32_t d;memcpy(&d,X4P(0x703e0cu)+1,4);assert(X4P(0x703e0cu)[0]==0xe8 && X4REL(0x703e11u,d)==LAUD_SPACE_DATA);}
    assert(!memcmp(X4P(0x703e16u),"\x48\x39\x88\x28\x03\x00\x00",7) && !memcmp(X4P(0x703e2fu),"\xba\x02\x00\x00\x00",5));
    /* the collect: X4's player's ship (0x9f9250) compared with the collector, the sound with "collect_drop", the take */
    {int32_t d;memcpy(&d,X4P(0x3cbcb5u)+1,4);assert(X4P(0x3cbcb5u)[0]==0xe8 && X4REL(0x3cbcbau,d)==LAUD_PLAYER_SHIP);}
    assert(!memcmp(X4P(0x3cbcd4u),"\x48\x3b\xdf\x0f\x85",5));                                     /* cmp rbx,rdi; jne */
    /* lea r9,[name+1]: compared in the image (the build table maps the string's first byte, the pin's) */
    {int32_t d;memcpy(&d,X4P(0x3cbce8u)+3,4);assert(!memcmp(X4P(0x3cbce8u),"\x4c\x8d\x0d",3) && X4P(0x3cbcefu)+d==X4P(LAUD_COLLECT_NAME)+1);}
    {int32_t d;memcpy(&d,X4P(0x3cbdadu)+3,4);assert(X4REL(0x3cbdb4u,d)==LAUD_SOUND_NONE);}        /* lea r8,[none] */
    {int32_t d;memcpy(&d,X4P(0x3cbdbcu)+3,4);assert(X4REL(0x3cbdc3u,d)==LAUD_SOUND_MANAGER);}     /* mov rcx,[manager] */
    assert(!memcmp(X4P(0x3cbd6bu),"\xc7\x44\x24\x60\x09\x00\x00\x00",8));                         /* the 13th argument 9 */
    {int32_t d;memcpy(&d,X4P(0x3cbd73u)+4,4);double v;memcpy(&v,X4P(0x3cbd7bu)+d,8);assert(v==-1.0);}   /* read in the image */
    assert(!memcmp(X4P(0x3cbdcbu),"\x48\x8b\xd3\x48\x8b\xce",6));                                 /* rdx the collector, rcx the drop */
    /* set_ambient_sound_state (lockstep_md_presentation.h): its execute sets the one global the ambient voices read */
    {int32_t d;memcpy(&d,X4P(0xc1e545u)+3,4);assert(!memcmp(X4P(0xc1e545u),"\x0f\x94\x05",3) && X4REL(0xc1e54cu,d)==0x38f9d6fu);}
    /* the attack alert: X4's functions as pinned */
    assert(laud_fn.alert==(laud_alert_fn)(void*)(X4P(LAUD_ALERT_FN)) && laud_fn.event==(laud_event_fn)(void*)(X4P(LAUD_ATTACK_EVENT)) &&
           laud_fn.pilot==(laud_pilot_fn)(void*)(X4P(LAUD_PILOT)));
    /* vfunc342: only for an event on itself (cmp rdx,rcx; jne), its cooldown read (comisd xmm2,[rcx+0x69a8]) and written after
     * the alert (movsd [rdi+0x69a8],xmm6), the start's value not used (lea rax,[rbx+0x50] right after the call) */
    assert(!memcmp(X4P(LAUD_ALERT_FN),"\x48\x3b\xd1\x0f\x85",5) && !memcmp(X4P(0x706886u),"\x66\x0f\x2f\x91\xa8\x69\x00\x00",8) &&
           !memcmp(X4P(0x7069a1u),"\xf2\x0f\x11\xb7\xa8\x69\x00\x00",8) && !memcmp(X4P(LAUD_ALERT_SOUND+5u),"\x48\x8d\x43\x50",4));
    /* its sound with X4's arguments: lea r8,[none]; mov rcx,[manager]; the 13th argument 0x51 */
    {int32_t d;memcpy(&d,X4P(0x70696au)+3,4);assert(!memcmp(X4P(0x70696au),"\x4c\x8d\x05",3) && X4REL(0x706971u,d)==LAUD_SOUND_NONE);}
    {int32_t d;memcpy(&d,X4P(0x706979u)+3,4);assert(!memcmp(X4P(0x706979u),"\x48\x8b\x0d",3) && X4REL(0x706980u,d)==LAUD_SOUND_MANAGER);}
    assert(!memcmp(X4P(0x70692au),"\xc7\x44\x24\x60\x51\x00\x00\x00",8));
    /* U::Player's vtable slot 342 (+0xab0) is vfunc342, and the AttackStartedEvent's dispatch calls a listener's +0xab0 */
    {const unsigned char *slot=X4P(0x2b329a8u+0xab0u);uintptr_t fn;memcpy(&fn,slot,8);assert(fn==(uintptr_t)X4P(LAUD_ALERT_FN));}
    assert(!memcmp(X4P(0x9c877au),"\x48\x8b\x02",3) && !memcmp(X4P(0x9c8797u),"\x48\x8b\xb0\xb0\x0a\x00\x00",7));
    /* StartAttackAction: the post's time is the thread's +0x300 (mov r12d,0x300; movsd xmm6,[r12+rsi] before the target's
     * constructor), the target's post follows on rbx (mov rcx,rbx; call PostEvent) */
    assert(!memcmp(X4P(0xb8c792u),"\x41\xbc\x00\x03\x00\x00",6) && !memcmp(X4P(0xb8c7ebu),"\xf2\x41\x0f\x10\x34\x34",6));
    {int32_t d;memcpy(&d,X4P(0xb8c831u)+1,4);assert(!memcmp(X4P(0xb8c82eu),"\x48\x8b\xcb\xe8",4) && X4REL(0xb8c836u,d)==0x99a3f0u);}
    /* GetPilot: the pilot post's entity through GetControlEntity 0x44d680 */
    {int32_t d;memcpy(&d,X4P(0x44f96bu)+1,4);assert(X4P(0x44f96bu)[0]==0xe8 && X4REL(0x44f970u,d)==0x44d680u);}
    VirtualFree(image,0,MEM_RELEASE);image=prior;memset(&laud_fn,0,sizeof(laud_fn));
    puts("local audio native image: the music call and its first instruction, its eleven Player sites with the music state, "
         "vfunc113's walk (class 0x57, the music filter, the data lookup, +0x328), Collectable::vfunc539's player test, "
         "sound and take with X4's arguments, set_ambient_sound_state's global PASS");
}
