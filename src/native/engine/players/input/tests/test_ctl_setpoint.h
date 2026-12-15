/* players/input/ctl_setpoint.h: X4's write of the throttle setpoint at a change of input device
 * is put back exactly while a session is live, whatever this client's own slot (1, 2, 3, 8:
 * the write hits slot 1's bank on every PC); 'observe' counts and keeps X4's value; off and
 * without a session X4's alone; the test op's setter. */
#include "x4/tests/input/controller_callbacks.h"
static const unsigned test_ctls_slots[] = {1, 2, 3, PILOT_SLOTS};
static void test_ctls_device_change(unsigned char *client) {
    /* on, a live session: every slot's client puts slot 1's setpoint back, bit for bit */
    ctls.mode = CTLS_ON;
    stats.active = 1;
    stats.issued = 500;
    for (unsigned i = 0; i < sizeof(test_ctls_slots) / sizeof(*test_ctls_slots); i++) {
        stats.slot = test_ctls_slots[i];
        test_ctls.value = 0.73f + (float)i;
        test_ctls.write = 1;
        const float before = test_ctls.value;
        ctls_dispatch(client);
        assert(test_ctls.calls == i + 1 && test_ctls.client == client &&
               !memcmp(&test_ctls.value, &before, 4));
        assert(ctls.restored == (LONG64)(i + 1) && ctls.changed == (LONG64)(i + 1) && ctls.last_tick == 500 &&
               ctls.last_after == 0.0f);
    }
    /* -0 against X4's +0 is a change of the simulation's bytes: put back as -0 */
    test_ctls.value = -0.0f;
    ctls_dispatch(client);
    {
        const float minus = -0.0f;
        assert(!memcmp(&test_ctls.value, &minus, 4) && ctls.restored == 5);
    }
    /* the call writes nothing (no device change, or the setpoint already 0): nothing to put back */
    test_ctls.write = 0;
    test_ctls.value = 0.5f;
    ctls_dispatch(client);
    assert(test_ctls.value == 0.5f && ctls.restored == 5 && ctls.changed == 5 && ctls.calls == 6);
    /* observe: counted, X4's value kept */
    ctls.mode = CTLS_OBSERVE;
    test_ctls.write = 1;
    test_ctls.value = 0.25f;
    ctls_dispatch(client);
    assert(test_ctls.value == 0.0f && ctls.calls == 7 && ctls.changed == 6 && ctls.restored == 5 &&
           ctls.last_before == 0.25f);
    /* without a session (single player, the menu) and off: X4's own, nothing counted */
    ctls.mode = CTLS_ON;
    stats.active = 0;
    test_ctls.value = 0.25f;
    ctls_dispatch(client);
    assert(test_ctls.value == 0.0f && ctls.calls == 7 && ctls.changed == 6 && test_ctls.calls == 8);
    ctls.mode = CTLS_OFF;
    stats.active = 1;
    test_ctls.value = 0.25f;
    ctls_dispatch(client);
    assert(test_ctls.value == 0.0f && ctls.calls == 7 && ctls.changed == 6 && test_ctls.calls == 9);
}

static void test_ctls_turns(void) {
    /* the rotation request's shaping by this PC's controller active: none in a live session, for
     * every slot's controller */
    {
        static unsigned char controller[1024];
        float request = 0.3f;
        ctls.shape_original_test = test_ctls_shape;
        ctls.shaped = ctls.shape_runs = 0;
        test_ctls.shapes = 0;
        ctls.mode = CTLS_ON;
        stats.active = 1;
        controller[CTLS_SHAPE_FLAG] = 1;
        for (unsigned i = 0; i < sizeof(test_ctls_slots) / sizeof(*test_ctls_slots); i++) {
            stats.slot = test_ctls_slots[i];
            ctls_shape_dispatch(controller, &request, 1.0f, 1.0f);
            assert(request == 0.3f && !test_ctls.shapes && ctls.shaped == (LONG64)(i + 1));
        }
        controller[CTLS_SHAPE_FLAG] = 0;
        ctls_shape_dispatch(controller, &request, 1.0f, 1.0f);
        assert(request == 0.3f && !test_ctls.shapes && ctls.shaped == 4 && ctls.shape_runs == 5);
        controller[CTLS_SHAPE_FLAG] = 1;
        ctls.mode = CTLS_OBSERVE;
        ctls_shape_dispatch(controller, &request, 1.0f, 1.0f);   /* X4's, counted */
        assert(request != 0.3f && test_ctls.shapes == 1 && ctls.shaped == 5 && ctls.shape_runs == 6);
        request = 0.3f;
        ctls.mode = CTLS_ON;
        stats.active = 0;
        ctls_shape_dispatch(controller, &request, 1.0f, 1.0f);   /* no session: X4's */
        assert(request != 0.3f && test_ctls.shapes == 2 && ctls.shaped == 5 && ctls.shape_runs == 6);
        stats.active = 1;
        ctls.shape_original_test = NULL;
    }
}

static void test_ctl_setpoint(void) {
    const uint32_t active_was = stats.active, slot_was = stats.slot;
    const uint64_t issued_was = stats.issued;
    static unsigned char client[1024], input[37376];
    ctls.original_test = test_ctls_original;
    ctls.setpoint_test = &test_ctls.value;
    ctls.calls = ctls.changed = ctls.restored = ctls.flips = 0;
    test_ctls.calls = 0;
    test_ctls_device_change(client);
    /* the test op: X4's setter with the other value, or the one asked for */
    ctls.input_test = input;
    ctls.setter_test = test_ctls_setter;
    input[CTLS_ACTIVE] = 0;
    assert(ctls_flip(-1) == 1 && ctls_flip(-1) == 0 && ctls_flip(1) == 1 && ctls_flip(1) == 1 &&
           ctls_flip(0) == 0 && ctls.flips == 5);
    test_ctls_turns();
    /* the synthetic image: no pins, nothing installed, the status says so */
    {
        unsigned char *const prior = image;
        image = NULL;
        assert(!ctls.installed && !ctls_arm(CTLS_ON) && !strcmp(ctls.why, "pins") && ctls.mode == CTLS_OFF &&
               ctls_intact());
        image = prior;
    }
    {
        char text[320];
        assert(ctls_status(text, sizeof(text)) > 0 &&
               strstr(text, "mode=off installed=0 intact=1 why=pins calls=7 changed=6 restored=5") &&
               strstr(text, "shaped=5 shape_calls=6 flips=5"));
    }
    ctls.original_test = NULL;
    ctls.setpoint_test = NULL;
    ctls.input_test = NULL;
    ctls.setter_test = NULL;
    ctls.mode = CTLS_OFF;
    ctls.why = "off";
    ctls.calls = ctls.changed = ctls.restored = ctls.flips = ctls.shaped = ctls.shape_runs = 0;
    ctls.last_tick = 0;
    ctls.last_before = ctls.last_after = 0.0f;
    stats.active = active_was;
    stats.slot = slot_was;
    stats.issued = issued_was;
    printf("ctl setpoint: X4's setpoint write at a device change put back exactly "
           "for slots 1/2/3/8, observe keeps it, "
           "off and no session X4's, the test op's setter; "
           "the rotation request's shaping by this PC's controller skipped for slots 1/2/3/8 PASS\n");
}
#include "x4/tests/input/controller.h"
