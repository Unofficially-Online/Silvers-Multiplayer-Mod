/* Check an order's component against X4's ship class. The mission tests supply both lookups. */
static unsigned char *uirep_component(uint64_t runtime);
static struct {
    unsigned char *(*component)(uint64_t);
    int (*ship)(const unsigned char *);
} mpp_cmd_tests;
#define mpp_cmd_component_test mpp_cmd_tests.component
#define mpp_cmd_ship_test mpp_cmd_tests.ship

static unsigned char *mpp_cmd_component(uint64_t id) {
    return mpp_cmd_component_test ? mpp_cmd_component_test(id) : uirep_component(id);
}

static int mpp_cmd_is_ship(const unsigned char *component) {
    void **vtable = NULL;
    if (mpp_cmd_ship_test) {
        return mpp_cmd_ship_test(component);
    }
    if (!component || !read_local(component, &vtable, sizeof(vtable)) || !vtable) {
        return 0;
    }
    typedef unsigned char (*class_test)(const void *, int);
    return ((class_test)vtable[0x11e0u / 8u])(component, 0x70) != 0;
}
