/* lockstep_ctl_setpoint.h: X4's write of the throttle setpoint at a change of input device (0x122dbb0) is put back
 * exactly while a session is live, whatever this client's own slot (1, 2, 3, 8: the write hits slot 1's bank on every PC);
 * 'observe' counts and keeps X4's value; off and without a session X4's alone; the test op's setter. */
static float test_ctls_value;static unsigned test_ctls_calls;static int test_ctls_write;static void *test_ctls_client;
static void test_ctls_original(void *client) {   /* X4's 0x122dbb0 as the hook sees it: the controller became active -> 0 */
    ++test_ctls_calls;test_ctls_client=client;
    if(test_ctls_write) test_ctls_value=0.0f;
}
static void test_ctls_setter(void *input,unsigned char value) {((unsigned char*)input)[CTLS_ACTIVE]=value;}
static unsigned test_ctls_shapes;
static void test_ctls_shape(void *controller,float *request,float max,float exponent) {   /* X4's 0xd94680: rounds by max */
    ++test_ctls_shapes;
    if(((unsigned char *)controller)[CTLS_SHAPE_FLAG]) *request=nextafterf(*request,max)*exponent;
}
static void test_ctl_setpoint(void) {
    const uint32_t active_was=stats.active,slot_was=stats.slot;const uint64_t issued_was=stats.issued;
    static unsigned char client[0x400],input[0x9200];
    ctls_original_test=test_ctls_original;ctls_setpoint_test=&test_ctls_value;
    ctls_calls=ctls_changed=ctls_restored=ctls_flips=0;test_ctls_calls=0;
    /* on, a live session: every slot's client puts slot 1's setpoint back, bit for bit */
    ctls_mode=CTLS_ON;stats.active=1;stats.issued=500;
    static const unsigned slots[]={1,2,3,PILOT_SLOTS};
    for(unsigned i=0;i<sizeof(slots)/sizeof(*slots);i++) {
        stats.slot=slots[i];test_ctls_value=0.73f+(float)i;test_ctls_write=1;const float before=test_ctls_value;
        ctls_dispatch(client);
        assert(test_ctls_calls==i+1 && test_ctls_client==client && !memcmp(&test_ctls_value,&before,4));
        assert(ctls_restored==(LONG64)(i+1) && ctls_changed==(LONG64)(i+1) && ctls_last_tick==500 && ctls_last_after==0.0f);
    }
    /* -0 against X4's +0 is a change of the simulation's bytes: put back as -0 */
    test_ctls_value=-0.0f;ctls_dispatch(client);
    {const float minus=-0.0f;assert(!memcmp(&test_ctls_value,&minus,4) && ctls_restored==5);}
    /* the call writes nothing (no device change, or the setpoint already 0): nothing to put back */
    test_ctls_write=0;test_ctls_value=0.5f;ctls_dispatch(client);
    assert(test_ctls_value==0.5f && ctls_restored==5 && ctls_changed==5 && ctls_calls==6);
    /* observe: counted, X4's value kept */
    ctls_mode=CTLS_OBSERVE;test_ctls_write=1;test_ctls_value=0.25f;ctls_dispatch(client);
    assert(test_ctls_value==0.0f && ctls_calls==7 && ctls_changed==6 && ctls_restored==5 && ctls_last_before==0.25f);
    /* without a session (single player, the menu) and off: X4's own, nothing counted */
    ctls_mode=CTLS_ON;stats.active=0;test_ctls_value=0.25f;ctls_dispatch(client);
    assert(test_ctls_value==0.0f && ctls_calls==7 && ctls_changed==6 && test_ctls_calls==8);
    ctls_mode=CTLS_OFF;stats.active=1;test_ctls_value=0.25f;ctls_dispatch(client);
    assert(test_ctls_value==0.0f && ctls_calls==7 && ctls_changed==6 && test_ctls_calls==9);
    /* the test op: X4's setter with the other value, or the one asked for */
    ctls_input_test=input;ctls_setter_test=test_ctls_setter;input[CTLS_ACTIVE]=0;
    assert(ctls_flip(-1)==1 && ctls_flip(-1)==0 && ctls_flip(1)==1 && ctls_flip(1)==1 && ctls_flip(0)==0 && ctls_flips==5);
    /* the rotation request's shaping by this PC's controller active: none in a live session, for every slot's controller */
    {   static unsigned char controller[0x400];float request=0.3f;
        ctls_shape_original_test=test_ctls_shape;ctls_shaped=ctls_shape_calls=0;test_ctls_shapes=0;
        ctls_mode=CTLS_ON;stats.active=1;controller[CTLS_SHAPE_FLAG]=1;
        for(unsigned i=0;i<sizeof(slots)/sizeof(*slots);i++) {
            stats.slot=slots[i];ctls_shape_dispatch(controller,&request,1.0f,1.0f);
            assert(request==0.3f && !test_ctls_shapes && ctls_shaped==(LONG64)(i+1));
        }
        controller[CTLS_SHAPE_FLAG]=0;ctls_shape_dispatch(controller,&request,1.0f,1.0f);
        assert(request==0.3f && !test_ctls_shapes && ctls_shaped==4 && ctls_shape_calls==5);
        controller[CTLS_SHAPE_FLAG]=1;ctls_mode=CTLS_OBSERVE;ctls_shape_dispatch(controller,&request,1.0f,1.0f);   /* X4's, counted */
        assert(request!=0.3f && test_ctls_shapes==1 && ctls_shaped==5 && ctls_shape_calls==6);
        request=0.3f;ctls_mode=CTLS_ON;stats.active=0;ctls_shape_dispatch(controller,&request,1.0f,1.0f);   /* no session: X4's */
        assert(request!=0.3f && test_ctls_shapes==2 && ctls_shaped==5 && ctls_shape_calls==6);
        stats.active=1;ctls_shape_original_test=NULL;
    }
    /* the synthetic image: no pins, nothing installed, the status says so */
    {unsigned char *const prior=image;image=NULL;
     assert(!ctls_installed && !ctls_arm(CTLS_ON) && !strcmp(ctls_why,"pins") && ctls_mode==CTLS_OFF && ctls_intact());
     image=prior;}
    {char text[320];assert(ctls_status(text,sizeof(text))>0 && strstr(text,"mode=off installed=0 intact=1 why=pins calls=7 changed=6 restored=5") &&
                           strstr(text,"shaped=5 shape_calls=6 flips=5"));}
    ctls_original_test=NULL;ctls_setpoint_test=NULL;ctls_input_test=NULL;ctls_setter_test=NULL;ctls_mode=CTLS_OFF;ctls_why="off";
    ctls_calls=ctls_changed=ctls_restored=ctls_flips=ctls_shaped=ctls_shape_calls=0;ctls_last_tick=0;ctls_last_before=ctls_last_after=0.0f;
    stats.active=active_was;stats.slot=slot_was;stats.issued=issued_was;
    printf("ctl setpoint: X4's setpoint write at a device change put back exactly for slots 1/2/3/8, observe keeps it, "
           "off and no session X4's, the test op's setter; "
           "the rotation request's shaping by this PC's controller skipped for slots 1/2/3/8 PASS\n");
}
/* The real image (9.00 and the hotfix): the pins (each one's change refused), installed on the mapped image; X4's own
 * 0x122dbb0 runs through the stub and the trampoline with a controller that became active (a fake input object and
 * GameClient, no presenter) and writes its clamped 0, which the hook puts back in a session and keeps without one; then
 * restored. */
static void test_ctl_setpoint_native_image(const char *path) {
    unsigned char *const prior=image;const uint32_t active_was=stats.active;
    image=test_pmath_map(path);
    assert(ctls_pins() && ctls_setter_pin());
    {const unsigned at[]={CTLS_ENTRY+2u,CTLS_ENTRY+CTLS_PIN_B_AT+0x13u,CTLS_ENTRY+CTLS_CLAMP_AT+5u,CTLS_ENTRY+CTLS_STORE_AT+4u,CTLS_CALLER+1u,
                         CTLS_SHAPE+8u,ctls_shape_calls_at[0]+1u,ctls_shape_calls_at[1]-11u,ctls_shape_calls_at[2]-15u};
     for(unsigned i=0;i<sizeof(at)/sizeof(*at);i++) {X4P(at[i])[0]^=1;assert(!ctls_pins());X4P(at[i])[0]^=1;}}
    assert(ctls_pins() && ctls_arm(CTLS_ON) && ctls_installed && ctls_shape_installed && ctls_intact() && X4P(CTLS_ENTRY)[0]==0xe9 &&
           X4P(CTLS_SHAPE)[0]==0xe9 && ctls_mode==CTLS_ON);
    {   /* the shaping through the hook: a live session skips it with +0x3d0 set; without one the trampoline runs X4's (+0x3d0
         * clear: X4 returns at once) */
        static unsigned char controller[0x400];float request=0.3f;ctls_shaped=ctls_shape_calls=0;
        stats.active=1;controller[CTLS_SHAPE_FLAG]=1;((ctls_shape_fn)(void *)X4P(CTLS_SHAPE))(controller,&request,1.0f,1.0f);
        assert(request==0.3f && ctls_shaped==1 && ctls_shape_calls==1);
        stats.active=0;controller[CTLS_SHAPE_FLAG]=0;((ctls_shape_fn)(void *)X4P(CTLS_SHAPE))(controller,&request,1.0f,1.0f);
        assert(request==0.3f && ctls_shaped==1 && ctls_shape_calls==1);
        stats.active=active_was;ctls_shaped=ctls_shape_calls=0;
    }
    {   static unsigned char input[0x9200],client[0x400];static void *no_presenter;
        void *const input_at=input,*const presenter_at=&no_presenter;
        memcpy(X4P(CTLS_INPUT),&input_at,8);memcpy(client+0x3b8,&presenter_at,8);
        float *const setpoint=(float *)(void *)X4P(CTLS_SETPOINT);float low=-1.0f,high=1.0f;
        memcpy(X4P(CTLS_MIN),&low,4);memcpy(X4P(0x2f4b76cu),&high,4);   /* the bank's limits */
        ctls_calls=ctls_changed=ctls_restored=0;
        /* a session: the pad became active (+0x8fd0 1, GameClient saw 0): X4 writes 0, the hook puts 0.6 back */
        stats.active=1;input[CTLS_ACTIVE]=1;client[0x3e3]=0;*setpoint=0.6f;
        ((ctls_fn)(void *)X4P(CTLS_ENTRY))(client);
        assert(*setpoint==0.6f && client[0x3e3]==1 && ctls_calls==1 && ctls_changed==1 && ctls_restored==1 && ctls_last_after==0.0f);
        /* no session: X4's own write stays */
        stats.active=0;input[CTLS_ACTIVE]=0;((ctls_fn)(void *)X4P(CTLS_ENTRY))(client);   /* back to the mouse: no write */
        input[CTLS_ACTIVE]=1;((ctls_fn)(void *)X4P(CTLS_ENTRY))(client);
        assert(*setpoint==0.0f && client[0x3e3]==1 && ctls_calls==1 && ctls_restored==1);
        memset(X4P(CTLS_INPUT),0,8);stats.active=active_was;
    }
    X4P(CTLS_ENTRY+1)[0]^=1;assert(!ctls_intact());X4P(CTLS_ENTRY+1)[0]^=1;
    X4P(CTLS_SHAPE+1)[0]^=1;assert(!ctls_intact());X4P(CTLS_SHAPE+1)[0]^=1;
    assert(ctls_arm(CTLS_OFF) && !ctls_installed && !ctls_shape_installed && !memcmp(X4P(CTLS_ENTRY),ctls_pin_a,CTLS_PIN_A) &&
           !memcmp(X4P(CTLS_SHAPE),ctls_shape_pin,CTLS_SHAPE_PIN) && ctls_pins() && ctls_mode==CTLS_OFF);
    ctls_calls=ctls_changed=ctls_restored=0;ctls_why="off";VirtualFree(ctls_page,0,MEM_RELEASE);ctls_page=NULL;
    VirtualFree(image,0,MEM_RELEASE);image=prior;
    printf("pinned native image ctl setpoint verified (entry, input reads, clamp, store, GameClient::Move's call, the setter, "
           "the shaping and its three calls; "
           "X4's write put back in a session through the hook, kept without one; restored)\n");
}
