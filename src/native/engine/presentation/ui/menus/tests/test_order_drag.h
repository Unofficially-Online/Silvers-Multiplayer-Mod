/* A dragged order drawn under its player's mouse (presentation/ui/menus/order_drag.h): which order, X4's answer for every other, the pins
 * of this build. X4's function, its components and the class test are the test's. */
static unsigned char todrag_ship[0x500], todrag_sector_a[16], todrag_sector_b[16], todrag_orders[4][16];
static void *todrag_list[2];
static unsigned todrag_calls;
static unsigned char todrag_answer;
static unsigned char todrag_stock(void *definition, void ***components, float *position, float *radius,
                                  unsigned char planned, const uint32_t *order) {
    (void)definition;
    (void)planned;
    (void)order;
    ++todrag_calls;
    todrag_list[0] = todrag_sector_a;
    todrag_list[1] = todrag_ship;
    components[0] = todrag_list;
    components[1] = todrag_answer == 2 ? todrag_list : todrag_list + 2;
    position[0] = 1;
    position[1] = 2;
    position[2] = 3;
    position[3] = 4;
    *radius = 5;
    return todrag_answer != 0;
}
static unsigned char *todrag_find(uint64_t id) {
    return id == 100 ? todrag_ship : id == 200 ? todrag_sector_b : id == 300 ? todrag_sector_a : NULL;
}
static int todrag_is_ship(unsigned char *component) {
    return component == todrag_ship;
}
/* One question of the map about the order of that id: whether it got the drag's place (2: X4's, 1: the drag's, 0: no). */
static unsigned todrag_ask(uint64_t id, uint32_t type) {
    void **vector[3] = {NULL, NULL, NULL};
    float position[4] = {0}, radius = 0;
    uint32_t value[4] = {type, 0, 0, 0};
    memcpy(value + 2, &id, 8);
    if (!odrag_location((void *)1, vector, position, &radius, 0, value)) {
        return 0;
    }
    assert(position[3] == 4 && radius == 5);
    if (vector[0] == vector[1]) {
        assert(position[0] == 1);
        return 2;
    }
    assert(vector[0][1] == (void *)todrag_ship);
    if (vector[0][0] == (void *)todrag_sector_b) {
        assert(position[0] == 10 && position[1] == 20 && position[2] == 30);
        return 1;
    }
    assert(vector[0][0] == (void *)todrag_sector_a && position[0] == 1 && position[1] == 2 &&
           position[2] == 3);
    return 2;
}
static void test_order_drag(void) {
    static unsigned char *queue[3];
    const float place[3] = {10, 20, 30};
    const int was = odrag_installed;
    odrag_original_test = todrag_stock;
    odrag_component_test = todrag_find;
    odrag_ship_test = todrag_is_ship;
    odrag_installed = 1;
    odrag_drawn = 0;
    todrag_answer = 1;
    todrag_calls = 0;
    for (uint64_t i = 0; i < 4; i++) {
        const uint64_t id = 1001 + i;
        memcpy(todrag_orders[i] + ODRAG_ORDER_ID, &id, 8);
    }
    for (unsigned i = 0; i < 3; i++) {
        queue[i] = todrag_orders[i];
    }
    {
        unsigned char **begin = queue, **end = queue + 3, *def = todrag_orders[3];
        memcpy(todrag_ship + ODRAG_QUEUE, &begin, 8);
        memcpy(todrag_ship + ODRAG_QUEUE + 8, &end, 8);
        memcpy(todrag_ship + ODRAG_DEFAULT, &def, 8);
    }
    /* nothing dragged: X4's answer */
    assert(todrag_ask(1002, ODRAG_VALUE_ORDER) == 2 && todrag_calls == 1 && !odrag_drawn);
    /* the second order: that one only, whatever asks; a value of another type with the same bits is none */
    assert(odrag_set(100, 2, 200, place) && todrag_ask(1002, ODRAG_VALUE_ORDER) == 1 &&
           todrag_ask(1001, ODRAG_VALUE_ORDER) == 2 && todrag_ask(1003, ODRAG_VALUE_ORDER) == 2);
    assert(todrag_ask(1002, 0xau) == 2 && odrag_drawn == 1);
    /* the queue's front ends: the order dragged stays the one, by its id, until the probe names it again */
    {
        unsigned char **begin = queue + 1;
        memcpy(todrag_ship + ODRAG_QUEUE, &begin, 8);
    }
    assert(todrag_ask(1002, ODRAG_VALUE_ORDER) == 1 && odrag_set(100, 1, 200, place) &&
           todrag_ask(1002, ODRAG_VALUE_ORDER) == 1);
    /* X4 has no location for it, or one without a component: X4's answer */
    todrag_answer = 0;
    assert(todrag_ask(1002, ODRAG_VALUE_ORDER) == 0);
    todrag_answer = 2;
    assert(todrag_ask(1002, ODRAG_VALUE_ORDER) == 2);
    todrag_answer = 1;
    /* the place's component is gone: X4's */
    odrag_at = 999;
    assert(todrag_ask(1002, ODRAG_VALUE_ORDER) == 2);
    odrag_at = 200;
    /* the default order */
    assert(odrag_set(100, 0, 200, place) && todrag_ask(1004, ODRAG_VALUE_ORDER) == 1 &&
           todrag_ask(1002, ODRAG_VALUE_ORDER) == 2);
    /* refused, and nothing stays drawn from before: a number past the queue, no ship, not a ship, no such place, not armed */
    assert(!odrag_set(100, 3, 200, place) && todrag_ask(1004, ODRAG_VALUE_ORDER) == 2);
    assert(!odrag_set(0, 1, 200, place) && !odrag_set(555, 1, 200, place) && !odrag_set(200, 1, 200, place) &&
           !odrag_set(100, 1, 0, place) && !odrag_set(100, 1, 555, place));
    odrag_installed = 0;
    assert(!odrag_set(100, 1, 200, place));
    odrag_installed = 1;
    assert(odrag_set(100, 1, 200, place));
    odrag_clear();
    assert(todrag_ask(1002, ODRAG_VALUE_ORDER) == 2);
    odrag_installed = was;
    odrag_original_test = NULL;
    odrag_component_test = NULL;
    odrag_ship_test = NULL;
    odrag_drawn = 0;
    assert(ODRAG_TRAMPOLINE >= ODRAG_STUB + 14 && ODRAG_TRAMPOLINE + sizeof(odrag_head) + 14 <= 0x40);
    printf("order drag: the dragged order at its player's mouse, every other as X4 has it; tests PASS\n");
}
static void test_order_drag_native_image(const char *path) {
    unsigned char *prior = image, *prior_base = pnat_base;
    image = test_pmath_map(path);
    pnat_base = image;
    assert(odrag_pins());
    X4P(ODRAG_LOCATION + 1)[0] ^= 1;
    assert(!odrag_pins());
    X4P(ODRAG_LOCATION + 1)[0] ^= 1;
    X4P(ODRAG_LOCATION + 0x700)[0] ^= 1;
    assert(!odrag_pins());
    X4P(ODRAG_LOCATION + 0x700)[0] ^= 1;
    for (unsigned i = 0; i < 5; i++) {
        X4P(odrag_callers[i] + 2)[0] ^= 1;
        assert(!odrag_pins());
        X4P(odrag_callers[i] + 2)[0] ^= 1;
    }
    assert(odrag_pins());
    // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    /* GetOrderLocationData reads the queue and the default order where this module does, and names the order by [order+8] as
     * type 0x11: mov rdx,[rcx+0x4b0] / mov rax,[rcx+0x4b8] / mov rdi,[rcx+0x4f8] / mov rbp,[rdi+8] / mov dword [rsp+0x38],0x11 */
    static const unsigned char begin[]={0x48,0x8b,0x91,0xb0,0x04,0,0},end[]={0x48,0x8b,0x81,0xb8,0x04,0,0},def[]={0x48,0x8b,0xb9,0xf8,0x04,0,0},
        id[]={0x48,0x8b,0x6f,0x08},type[]={0xc7,0x44,0x24,0x38,0x11,0,0,0};
    assert(!memcmp(X4P(0x1f82c8u),begin,7) && !memcmp(X4P(0x1f82cfu),end,7) && !memcmp(X4P(0x1f82b5u),def,7) && !memcmp(X4P(0x1f830eu),id,4) && !memcmp(X4P(0x1f8312u),type,8));
    // clang-format on
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    pnat_base = prior_base;
    printf("order drag: the pinned order location of this build; tests PASS\n");
}
