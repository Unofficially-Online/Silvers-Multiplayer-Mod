/* native_gate_anim_clock (lockstep_anim_clock.h): the advance runs at the end of the finished stages and the thread's game
 * time is back afterwards (earlier, later, the same, no thread time, not installed); the stub's bytes; refusals on the plain
 * image; the pinned build's site, pins and the time reads. No X4 code runs. */
static double test_animc_time;static int test_animc_have_time;
static double *test_animc_now(void) {return test_animc_have_time?&test_animc_time:NULL;}
static double test_animc_seen;static unsigned test_animc_calls;static void *test_animc_unit;static unsigned char test_animc_next;
static unsigned char test_animc_slot(void *unit,unsigned char next,void *unused) {
    assert(!unused);test_animc_seen=test_animc_time;test_animc_unit=unit;test_animc_next=next;++test_animc_calls;return 0x5a;
}
static uint64_t test_animc_bits(double v) {uint64_t b;memcpy(&b,&v,8);return b;}
static double test_animc_game_time=1000.0;
static unsigned test_local;
static unsigned test_animc_local(void) {return test_local;}
static unsigned char *test_animc_owner;   /* the registry's answer for any ID (rule 'events', the owner's class) */
static unsigned char *test_animc_owner_find(uint64_t id) {(void)id;return test_animc_owner;}
/* A fake listener {vtable, state}: its slot 0x11b0 answers its state. */
static const uint64_t *test_animc_listener_state(void *listener) {return ((const uint64_t **)listener)[1];}
static unsigned test_animc_scope_value;
static unsigned test_animc_scope(void) {return test_animc_scope_value;}
static int test_animc_cache_frame;
static USHORT test_animc_capture(void **frames,unsigned capacity) {
    if(!capacity) return 0;
    frames[0]=pnat_base+(test_animc_cache_frame?0x3d4b00u:0x1165f99u);return 1;
}
/* The contexts the clock holds a unit with waiting listeners in: what a client draws (render, camera, a cache build on the
 * stack), not a player's own code (presentation scope, UI Move, view call, dispatch: player 1's runs unscoped). */
static void test_anim_clock_contexts(void) {
    const int si=animl_installed,sr=animl_cache_rule;unsigned (*ss)(void)=animl_scope_test;USHORT (*sc)(void **,unsigned)=animl_capture_test;
    unsigned char *sb=pnat_base;
    animl_installed=1;animl_cache_rule=1;animl_scope_test=test_animc_scope;animl_capture_test=test_animc_capture;
    pnat_base=(unsigned char *)(uintptr_t)0x40000000u;test_animc_cache_frame=0;
    static const unsigned own[]={VIEW_UI_PRESENT,VIEW_UI_VIEW,VIEW_UI_DISPATCH,VIEW_UI_SLOT6};
    for(unsigned i=0;i<sizeof(own)/sizeof(*own);i++) {test_animc_scope_value=own[i];assert(!animl_local_context());}
    test_animc_scope_value=VIEW_UI_RENDER;assert(animl_local_context()==VIEW_UI_RENDER);
    test_animc_scope_value=VIEW_UI_CAMERA;assert(animl_local_context()==VIEW_UI_CAMERA);
    test_animc_scope_value=VIEW_UI_NONE;assert(!animl_local_context());
    test_animc_cache_frame=1;assert(animl_local_context()==VIEW_UI_SCOPES);
    test_animc_scope_value=VIEW_UI_PRESENT;assert(!animl_local_context());   /* a presentation scope is the player's own code */
    test_animc_scope_value=VIEW_UI_NONE;animl_cache_rule=0;assert(!animl_local_context());animl_cache_rule=1;
    /* native_gate_anim_clock_present: the render pass inside a presentation scope (pres_open and render_rng_in_slot on the
     * frame thread) is drawn; the scope's UI and dispatch (no render pass), another thread, or the switch off: not. */
    {   const DWORD su=ui_thread;const LONG sp=pres_open,sr2=render_rng_in_slot;const int sw=animc_present_render;
        unsigned (*sl)(void)=animc_local_test;animc_local_test=NULL;
        ui_thread=GetCurrentThreadId();test_animc_scope_value=VIEW_UI_PRESENT;test_animc_cache_frame=0;
        pres_open=1;render_rng_in_slot=1;animc_present_render=0;assert(!animc_context());
        animc_present_render=1;assert(animc_context()==VIEW_UI_PRESENT);
        render_rng_in_slot=0;assert(!animc_context());render_rng_in_slot=1;
        pres_open=0;test_animc_scope_value=VIEW_UI_NONE;assert(!animc_context());pres_open=1;test_animc_scope_value=VIEW_UI_PRESENT;
        ui_thread=su+1;assert(!animc_context());ui_thread=GetCurrentThreadId();
        test_animc_scope_value=VIEW_UI_RENDER;assert(animc_context()==VIEW_UI_RENDER);   /* animl's answer first */
        {char out[256];assert(animc_status(out,sizeof(out))>0 && strstr(out," present=1 "));}
        ui_thread=su;pres_open=sp;render_rng_in_slot=sr2;animc_present_render=sw;animc_local_test=sl;
    }
    animl_installed=0;assert(!animl_local_context());
    animl_installed=si;animl_cache_rule=sr;animl_scope_test=ss;animl_capture_test=sc;pnat_base=sb;
    puts("animation clock contexts: render, camera and cache builds held; a player's presentation, UI, view and dispatch not; with the present switch the render pass inside a presentation scope PASS");
}
static double test_animc_game(void) {return test_animc_game_time;}
static void test_anim_clock(void) {
    double *(*saved_now)(void)=animc_now;animc_now=test_animc_now;double (*saved_game)(void)=animc_game;animc_game=test_animc_game;
    test_animc_game_time=1000.0;animc_held=0;
    const int saved_installed=animc_installed;
    animc_calls=animc_earlier=animc_later=animc_same=animc_native=0;
    static unsigned char unit[16];const uint64_t fn=(uint64_t)(uintptr_t)test_animc_slot;
    /* Installed, the stages ended before the thread's time: the slot runs at their end, the time is back after. */
    animc_installed=1;test_animc_have_time=1;test_animc_time=100.5;
    assert((animc_advance(unit,NULL,fn,test_animc_bits(97.25))&0xff)==0x5a && test_animc_seen==97.25 && test_animc_time==100.5);
    assert(test_animc_unit==unit && test_animc_next==1 && animc_earlier==1);
    /* A sampler ahead of the thread's time (the end later than now): the end too. */
    assert((animc_advance(unit,NULL,fn,test_animc_bits(101.0))&0xff)==0x5a && test_animc_seen==101.0 && test_animc_time==100.5 && animc_later==1);
    /* The same time: nothing to change. */
    assert((animc_advance(unit,NULL,fn,test_animc_bits(100.5))&0xff)==0x5a && test_animc_seen==100.5 && animc_same==1);
    /* No thread time yet, an end that is no number, or not installed: X4's call as it was. */
    test_animc_have_time=0;assert((animc_advance(unit,NULL,fn,test_animc_bits(97.0))&0xff)==0x5a && animc_native==1);
    test_animc_have_time=1;{double nan_end=NAN;assert((animc_advance(unit,NULL,fn,test_animc_bits(nan_end))&0xff)==0x5a && test_animc_seen==100.5 && animc_native==2);}
    animc_installed=0;assert((animc_advance(unit,NULL,fn,test_animc_bits(90.0))&0xff)==0x5a && test_animc_seen==100.5 && animc_native==3);
    assert(animc_calls==6 && test_animc_calls==6);
    /* A sampler ahead of the simulation: the end lies past the game time, so the sequence holds (no call, 0); at the game
     * time itself it goes on. */
    animc_installed=1;test_animc_time=100.5;test_animc_game_time=100.75;
    assert((animc_advance(unit,NULL,fn,test_animc_bits(101.0))&0xff)==0 && test_animc_calls==6 && animc_held==1 && test_animc_time==100.5);
    test_animc_game_time=101.0;
    assert((animc_advance(unit,NULL,fn,test_animc_bits(101.0))&0xff)==0x5a && test_animc_seen==101.0 && test_animc_calls==7 && animc_later==2);
    animc_installed=0;test_animc_game_time=1000.0;
    const LONG64 calls_before=animc_calls;
    /* A held sample leaves nothing in the sequence's cache: +0x68 is +infinity (no hit, no store) until the next set-state. */
    {   __declspec(align(16)) unsigned char sequence[0x90];memset(sequence,0,sizeof(sequence));double cached=97.0;memcpy(sequence+0x68,&cached,8);
        animc_installed=1;test_animc_have_time=1;test_animc_time=100.5;test_animc_game_time=100.75;
        assert((animc_advance(unit,sequence,fn,test_animc_bits(101.0))&0xff)==0 && animc_held==2);
        memcpy(&cached,sequence+0x68,8);assert(isinf(cached) && cached>0);
        test_animc_game_time=1000.0;
    }
    /* A client's own sample of a SequenceControlUnit with listeners waiting: it does not go on, the cache is not kept; the
     * simulation's goes on. Another unit's slot (an engine jet's), or no listener waiting: as before. */
    {   static unsigned char *fake_image;unsigned char *saved_image=image;
        if(!fake_image) fake_image=VirtualAlloc(NULL,0x1170000,MEM_RESERVE,PAGE_NOACCESS);
        assert(fake_image);image=fake_image;
        const uint64_t seq_fn=(uint64_t)(uintptr_t)(image+ANIMC_SEQ_SLOT6);
        /* The unit: its next state (key 0x77) at +0x30, two listeners waiting at +0x40..+0x48, each with its state at slot 0x11b0. */
        static uint64_t next_state[2]={0x77,0},other_state[2]={0x55,0};
        static void *listener_vt[0x11b0/8+1];static void *listeners[2][2];static void *waiting[2];
        listener_vt[0x11b0/8]=(void*)test_animc_listener_state;
        listeners[0][0]=listener_vt;listeners[0][1]=other_state;listeners[1][0]=listener_vt;listeners[1][1]=next_state;
        waiting[0]=listeners[0];waiting[1]=listeners[1];
        __declspec(align(16)) unsigned char su[0x60];memset(su,0,sizeof(su));
        void *b=&waiting[0],*e=&waiting[2],*nx=next_state;memcpy(su+0x40,&b,8);memcpy(su+0x48,&e,8);memcpy(su+0x30,&nx,8);
        __declspec(align(16)) unsigned char sequence[0x90];memset(sequence,0,sizeof(sequence));
        unsigned (*saved_local)(void)=animc_local_test;
        animc_local_test=NULL;assert(!animc_local_hold(su,seq_fn,NULL));   /* the listener rule is not armed: the simulation's */
        test_local=1;animc_local_test=test_animc_local;
        assert(animc_local_rule==1 && animc_local_hold(su,seq_fn,NULL) && !animc_local_hold(su,fn,NULL) && !animc_local_hold(NULL,seq_fn,NULL));
        /* 'any' (the default): any listener waiting holds it, also one waiting for another state (a state reached through
         * an unconditional transition in the same set-state), and with no next state read. */
        {void *one=&waiting[1];memcpy(su+0x48,&one,8);assert(animc_local_hold(su,seq_fn,NULL));memcpy(su+0x48,&e,8);}
        {void *none=NULL;memcpy(su+0x30,&none,8);assert(animc_local_hold(su,seq_fn,NULL));memcpy(su+0x30,&nx,8);}
        /* 'next': only a listener waiting for the next state; another state's listener, or no next state: not held. */
        animc_local_rule=2;assert(animc_local_hold(su,seq_fn,NULL));
        {void *one=&waiting[1];memcpy(su+0x48,&one,8);assert(!animc_local_hold(su,seq_fn,NULL));memcpy(su+0x48,&e,8);}
        {void *none=NULL;memcpy(su+0x30,&none,8);assert(!animc_local_hold(su,seq_fn,NULL));memcpy(su+0x30,&nx,8);}
        animc_local_rule=1;
        memcpy(su+0x48,&b,8);assert(!animc_local_hold(su,seq_fn,NULL));animc_local_rule=2;assert(!animc_local_hold(su,seq_fn,NULL));
        animc_local_rule=1;memcpy(su+0x48,&e,8);   /* nobody waits */
        animc_local_rule=0;assert(!animc_local_hold(su,seq_fn,NULL));animc_local_rule=1;          /* 'ends': the clock alone */
        const unsigned before=test_animc_calls;
        assert((animc_advance(su,sequence,seq_fn,test_animc_bits(99.0))&0xff)==0 && animc_local==1 && test_animc_calls==before);
        {double c;memcpy(&c,sequence+0x68,8);assert(isinf(c));}
        /* 'events': nobody waits, but a state of the unit's definition ([unit+0x38], {begin, end} of state pointers) has a
         * transition (state +0x30 {begin, end}, 0x90 bytes) with triggers (+0x58) and event types (+0x70), and the unit's
         * owner ([[unit+8]+0x58], the registry's object) is a weapon (U::Turret here): held (2), counted in events= and in
         * the definition's holds, the cache not kept. The same definition under a production module's sequence (a station's
         * part): not held, counted as passed. A definition whose transitions take no event (none with types, or one without
         * triggers: taken at once) or no definition: not held; 'any' does not hold it; the simulation's sample goes on. */
        {   memset(animc_definitions,0,sizeof(animc_definitions));animc_definition_count=0;memcpy(su+0x48,&b,8);
            static uint32_t types[2]={0x86,0x1fc};static uint64_t triggers[2];
            static __declspec(align(16)) unsigned char takes[2*0x90],none_take[2*0x90];
            memset(takes,0,sizeof(takes));memset(none_take,0,sizeof(none_take));
            void *tb=&triggers[0],*te=&triggers[1],*yb=&types[0],*ye=&types[2];
            memcpy(takes+0x90+0x58,&tb,8);memcpy(takes+0x90+0x60,&te,8);memcpy(takes+0x90+0x70,&yb,8);memcpy(takes+0x90+0x78,&ye,8);
            memcpy(none_take+0x58,&tb,8);memcpy(none_take+0x60,&te,8);                  /* triggers, no event types */
            memcpy(none_take+0x90+0x70,&yb,8);memcpy(none_take+0x90+0x78,&ye,8);         /* event types, no triggers */
            static unsigned char state_a[0x40],state_b[0x40],state_c[0x40];
            const uint64_t gun_key=0x7ce2e88a3457435dULL;memcpy(state_c,&gun_key,8);
            void *f=takes,*l=takes+2*0x90;memcpy(state_a+0x30,&f,8);memcpy(state_a+0x38,&l,8);
            f=none_take;l=none_take+2*0x90;memcpy(state_b+0x30,&f,8);memcpy(state_b+0x38,&l,8);
            static void *events_states[2],*quiet_states[2],*events_def[2],*quiet_def[2];
            events_states[0]=state_c;events_states[1]=state_a;quiet_states[0]=state_c;quiet_states[1]=state_b;
            events_def[0]=&events_states[0];events_def[1]=&events_states[2];quiet_def[0]=&quiet_states[0];quiet_def[1]=&quiet_states[2];
            void *d=events_def,*q=quiet_def,*nothing=NULL;
            /* the owner: the sequence [su+8] names runtime ID 0x6f203 at +0x58; the registry (the test's) gives a turret */
            static __declspec(align(16)) unsigned char owner_seq[0x60],turret[16],module[16];
            const uint64_t owner_id=0x6f203;memcpy(owner_seq+0x58,&owner_id,8);
            void *turret_vt=image+0x2b6e910u,*module_vt=image+0x2b40000u,*seqp=owner_seq;
            memcpy(turret,&turret_vt,8);memcpy(module,&module_vt,8);memcpy(su+8,&seqp,8);
            test_animc_owner=turret;animc_owner_test=test_animc_owner_find;
            memcpy(su+0x38,&d,8);
            animc_local_rule=1;assert(!animc_local_hold(su,seq_fn,NULL));                 /* 'any': nobody waits */
            animc_definition_t *held=NULL;
            animc_local_rule=3;assert(animc_local_hold(su,seq_fn,&held)==2 && animc_definition_count==1 && held && held->takes && held->states==2);
            assert(animc_local_hold(su,seq_fn,NULL)==2 && animc_definition_count==1);    /* the verdict is kept */
            assert(held->owner_vt==0x2b6e910u && held->first_key==gun_key && held->type_count==2 && held->types[0]==0x86 && held->passed==0);
            test_local=0;assert(!animc_local_hold(su,seq_fn,NULL));test_local=1;          /* the simulation's own sample */
            /* every weapon class holds; another owner, an owner the registry does not know or no owner ID: passed */
            for(unsigned i=0;i<ANIMC_WEAPONS;i++) {void *vt=image+animc_weapon_vt[i];memcpy(turret,&vt,8);assert(animc_local_hold(su,seq_fn,NULL)==2);}
            memcpy(turret,&turret_vt,8);
            test_animc_owner=module;assert(!animc_local_hold(su,seq_fn,NULL) && held->passed==1 && held->owner_vt==0x2b40000u);
            test_animc_owner=NULL;assert(!animc_local_hold(su,seq_fn,NULL) && held->passed==2 && held->owner_vt==0);
            memset(owner_seq+0x58,0,8);test_animc_owner=turret;assert(!animc_local_hold(su,seq_fn,NULL) && held->passed==3);
            memcpy(owner_seq+0x58,&owner_id,8);
            {char row[256];test_animc_owner=module;assert(!animc_local_hold(su,seq_fn,NULL));test_animc_owner=turret;
             assert(animc_definition_row_text(0,row,sizeof(row))>0 && !animc_definition_row_text(1,row,sizeof(row)));
             assert(animc_definition_row_text(0,row,sizeof(row))>0);
             assert(!strcmp(row,"index=0 states=2 first=7ce2e88a3457435d takes=1 types=2:86,1fc owner=2b40000 weapon=0 holds=0 passed=4"));}
            memcpy(su+0x38,&q,8);assert(!animc_local_hold(su,seq_fn,NULL) && animc_definition_count==2);   /* takes no event */
            memcpy(su+0x38,&nothing,8);assert(!animc_local_hold(su,seq_fn,NULL));
            /* A definition's memory taken by another (other {begin, end} at the same address): read again, its counts from zero. */
            {   static void *moved_states[2];moved_states[0]=state_c;moved_states[1]=state_b;
                memcpy(su+0x38,&d,8);void *was[2]={events_def[0],events_def[1]};
                events_def[0]=&moved_states[0];events_def[1]=&moved_states[2];
                assert(!animc_local_hold(su,seq_fn,&held) && held && !held->takes && held->passed==0 && animc_definition_count==2);
                events_def[0]=was[0];events_def[1]=was[1];
                assert(animc_local_hold(su,seq_fn,&held)==2 && held->takes && animc_definition_count==2);
            }
            memcpy(su+0x48,&e,8);assert(animc_local_hold(su,seq_fn,NULL)==1);memcpy(su+0x48,&b,8);   /* waiting listeners: as 'any' */
            memcpy(su+0x38,&d,8);double cached=97.0;memcpy(sequence+0x68,&cached,8);
            const unsigned calls_now=test_animc_calls;const LONG64 holds_before=held->holds;
            assert((animc_advance(su,sequence,seq_fn,test_animc_bits(99.0))&0xff)==0 && animc_local==2 && animc_local_events==1 && test_animc_calls==calls_now);
            assert(held->holds==holds_before+1);
            memcpy(&cached,sequence+0x68,8);assert(isinf(cached));
            {char out[384];assert(animc_status(out,sizeof(out))>0 && strstr(out," local=2 events=1 passed=4 rule=events ") && strstr(out," defs=2 weapons=1 "));}
            /* the table: 4,096 slots by address, filled to 7/8; a full table still answers (not kept) */
            {   static void *many_defs[ANIMC_DEFINITIONS][2];memset(animc_definitions,0,sizeof(animc_definitions));animc_definition_count=0;
                unsigned kept=0;
                for(unsigned i=0;i<ANIMC_DEFINITIONS;i++) {
                    many_defs[i][0]=&events_states[0];many_defs[i][1]=&events_states[2];void *m=many_defs[i];memcpy(su+0x38,&m,8);
                    animc_definition_t *got=NULL;assert(animc_local_hold(su,seq_fn,&got)==2);kept+=got!=NULL;
                }
                assert(kept==ANIMC_DEFINITIONS-ANIMC_DEFINITIONS/8u && animc_definition_count==kept);
            }
            animc_local_rule=1;memcpy(su+0x48,&e,8);memcpy(su+0x38,&nothing,8);memset(su+8,0,8);animc_local_events=0;animc_events_passed=0;
            memset(animc_definitions,0,sizeof(animc_definitions));animc_definition_count=0;animc_owner_test=NULL;test_animc_owner=NULL;
        }
        test_local=0;assert(!animc_local_hold(su,seq_fn,NULL));
        animc_local_test=saved_local;image=saved_image;animc_local=0;animc_held=1;animc_installed=0;
        animc_calls=calls_before;
    }
    /* The stub: movq r9,xmm1; mov r8,[rax+0x30]; mov rdx,rdi (the sampled sequence); mov r10,back; push r10; mov rax,handler;
     * jmp rax. No call: the handler returns to X4's own return address, and no frame of the page is ever on the stack. */
    {   unsigned char stub[64];void *handler=(void*)0x1122334455667788ull,*back=(void*)0x0102030405060708ull;
        const unsigned n=animc_write_stub(stub,handler,back);
        static const unsigned char head[12]={0x66,0x49,0x0f,0x7e,0xc9,0x4c,0x8b,0x40,0x30,0x48,0x89,0xfa};
        assert(n==36 && !memcmp(stub,head,12) && stub[12]==0x49 && stub[13]==0xba && !memcmp(stub+14,&back,8));
        assert(stub[22]==0x41 && stub[23]==0x52 && stub[24]==0x48 && stub[25]==0xb8 && !memcmp(stub+26,&handler,8));
        assert(stub[34]==0xff && stub[35]==0xe0);
    }
    /* The five bytes lie in one 16-byte block, before the call they replace the arguments of. */
    assert(((ANIMC_SITE+4u)&~15u)==(ANIMC_SITE&~15u) && ANIMC_BACK==ANIMC_SITE+8u && ANIMC_SITE>ANIMC_SAMPLE && ANIMC_BACK<ANIMC_SAMPLE+ANIMC_SAMPLE_SIZE);
    /* Refusals on the plain image: the site's bytes are not X4's. */
    {   const uint64_t si=stats.issued;const uint32_t sa=stats.active;const int sb=boot_mode,sp=boot_phase;const DWORD su=ui_thread;
        stats.active=1;boot_mode=1;boot_phase=0;stats.issued=0;ui_thread=GetCurrentThreadId();
        assert(!animc_arm(4) && !strcmp(animc_why,"rule") && !animc_arm(-1) && !animc_installed);   /* no such rule */
        assert(!animc_arm(1) && !strcmp(animc_why,"pins") && !animc_installed);
        stats.issued=5;assert(!animc_arm(1) && !strcmp(animc_why,"late"));
        stats.issued=si;stats.active=sa;boot_mode=sb;boot_phase=sp;ui_thread=su;animc_why="-";
    }
    {char out[256];assert(animc_status(out,sizeof(out))>0 && strstr(out,"installed=0 calls=8 earlier=1 later=2 same=1 native=3 held=1 "));}
    animc_installed=saved_installed;animc_now=saved_now;animc_game=saved_game;animc_calls=animc_earlier=animc_later=animc_same=animc_native=animc_held=0;
    printf("animation clock: the advance at the end of the finished stages, the thread's time back; held samples uncached; a client's own sample of a unit with waiting listeners held; stub, refusals PASS\n");
}
static void test_anim_clock_image(const char *path) {
    FILE *file=fopen(path,"rb");assert(file);IMAGE_DOS_HEADER dos;IMAGE_NT_HEADERS64 nt;
    assert(fread(&dos,1,sizeof(dos),file)==sizeof(dos) && dos.e_magic==IMAGE_DOS_SIGNATURE && dos.e_lfanew>0 && dos.e_lfanew<4096);
    assert(!fseek(file,dos.e_lfanew,SEEK_SET) && fread(&nt,1,sizeof(nt),file)==sizeof(nt) && nt.OptionalHeader.SizeOfImage==0x6fa9000);
    unsigned char *prior=image;image=VirtualAlloc(NULL,nt.OptionalHeader.SizeOfImage,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);assert(image);
    for(unsigned i=0;i<nt.FileHeader.NumberOfSections;i++) {
        IMAGE_SECTION_HEADER section;assert(fread(&section,1,sizeof(section),file)==sizeof(section));long next=ftell(file);
        if(section.SizeOfRawData) {
            assert(!fseek(file,section.PointerToRawData,SEEK_SET));
            assert(fread(image+section.VirtualAddress,1,section.SizeOfRawData,file)==section.SizeOfRawData);
        }
        assert(!fseek(file,next,SEEK_SET));
    }
    fclose(file);
    assert(animc_pins());
    /* The call the site's arguments belong to (call [rax+0x30], the unit's slot 6) and the end of the walk in xmm1:
     * movsd xmm1,[rdi+8] (the start) at 0x1165f35, each stage's end moved into xmm1 at 0x1165f77. */
    assert(!memcmp(image+0x1165f96,"\xff\x50\x30\x84\xc0",5) && !memcmp(image+0x1165f8e,"\x48\x8b\x01",3));
    assert(!memcmp(image+0x1165f35,"\xf2\x0f\x10\x4f\x08",5) && !memcmp(image+0x1165f77,"\x0f\x28\xc8",3));
    /* rdi is the sequence for the whole sample (mov rdi,rcx at 0x1165eef, the callee-saved push at 0x1165ee5), and its cached
     * sample is read and stored there: the time compared at 0x1165f03 (subsd [rcx+0x68]) and stored only above it (comisd
     * [rdi+0x68]; jbe; movsd [rdi+0x68] at 0x1165fa8/0x1165fc1). */
    assert(!memcmp(image+0x1165eef,"\x48\x8b\xf9",3) && !memcmp(image+0x1165ee5,"\x57",1) && !memcmp(image+0x1165f03,"\xf2\x0f\x5c\x41\x68",5));
    assert(!memcmp(image+0x1165fa8,"\x66\x0f\x2f\x77\x68\x76",6) && !memcmp(image+0x1165fc1,"\x66\x0f\x2f\x77\x68\x76",6));
    /* The places that take the thread's time: slot 6 reads TLS+0x300 for the stage count (0x1169fe2), the set-state for the
     * new stage (0x116a243 with the reset, 0x116a269 without), and the queue starts it there when every stage is over (0x11659cd). */
    assert(!memcmp(image+0x1169fda,"\xb8\x00\x03\x00\x00",5) && !memcmp(image+0x1169fe2,"\xf2\x0f\x10\x0c\x38",5));
    assert(!memcmp(image+0x116a264,"\xb8\x00\x03\x00\x00",5) && !memcmp(image+0x116a269,"\xf2\x0f\x10\x14\x30",5));
    assert(!memcmp(image+0x11659cd,"\xf2\x0f\x11\x53\x08",5));
    /* The SequenceControlUnit's slot 6 is 0x1169f40 (vtable 0x2c80090, relocated absolute address, preferred base 0x140000000). */
    assert(*(uint64_t*)(image+0x2c80090+0x30)==0x140000000ull+0x1169f40u);
    /* Rule 'events' holds a unit whose owner is a weapon: the five primary vtables are those classes' (RTTI: the complete
     * object locator before the vtable, its type descriptor at +12, the name at +16). */
    {   static const char *const names[ANIMC_WEAPONS]={".?AVWeapon@U@@",".?AVTurret@U@@",".?AVMissileTurret@U@@",".?AVMissileLauncher@U@@",".?AVBombLauncher@U@@"};
        for(unsigned i=0;i<ANIMC_WEAPONS;i++) {
            const uint64_t col=*(uint64_t*)(image+animc_weapon_vt[i]-8)-0x140000000ull;
            const uint32_t td=*(uint32_t*)(image+col+12);
            assert(*(uint32_t*)(image+col)==1 && *(uint32_t*)(image+col+4)==0 && !strcmp((const char*)image+td+16,names[i]));
        }
    }
    /* The hold's test of a waiting listener's state: 0x1169a90 asks each listener's slot 0x11b0 and compares the state's first
     * word with the new state's (cmp [r12],rcx); slot 6 takes the next state from [unit+0x30]. */
    assert(!memcmp(image+0x1169b0a,"\xff\x90\xb0\x11\x00\x00",6) && !memcmp(image+0x1169b13,"\x49\x39\x0c\x24",4));
    assert(!memcmp(image+0x1169f56,"\x4c\x8b\x41\x30",4));
    /* Rule 'events' reads the unit's definition as the constructor stores it (mov rdi,r9; mov [r14+0x38],rdi) and walks it
     * ({begin, end} of state pointers, 0x11692d2), and each state's transitions as Attach does: {begin, end} at +0x30/+0x38,
     * 0x90 bytes each, the triggers at +0x58/+0x60 (none: taken at once), the event types at +0x70/+0x78. */
    assert(!memcmp(image+0x1169202,"\x49\x8b\xf9",3) && !memcmp(image+0x1169251,"\x49\x89\x7e\x38",4));
    assert(!memcmp(image+0x11692d2,"\x4d\x8b\x46\x38\x49\x8b\x08\x49\x8b\x50\x08",11));
    assert(!memcmp(image+0x116a089,"\x48\x8b\x46\x28\x48\x8b\x48\x38\x4c\x8b\x68\x30",12));
    assert(!memcmp(image+0x116a0b2,"\x4d\x8d\x7d\x78\x49\x8b\x47\xe8\x49\x39\x47\xe0",12));
    assert(!memcmp(image+0x116a0cf,"\x4d\x8b\x37\x49\x8b\x7f\xf8",7) && !memcmp(image+0x116a141,"\x49\x81\xc5\x90\x00\x00\x00",7));
    image[ANIMC_SITE]^=1;assert(!animc_pins());image[ANIMC_SITE]^=1;
    assert(ANIMC_BACK==0x1165f96u+3u);   /* the return address the stub pushes is the one X4's call [rax+0x30] pushes */
    image[0x1169f40+0x20]^=1;assert(!animc_pins());image[0x1169f40+0x20]^=1;
    assert(VirtualFree(image,0,MEM_RELEASE));image=prior;
    puts("animation clock native site, pins, the unit's slot 6 and the time reads verified");
}
