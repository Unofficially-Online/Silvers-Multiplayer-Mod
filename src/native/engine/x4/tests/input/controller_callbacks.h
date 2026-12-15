/* Synthetic controller entry points exercise the same callbacks as the native input fixture. */
static struct {
    float value;
    unsigned calls, shapes;
    int write;
    void *client;
} test_ctls;
static void test_ctls_original(
        void *client) {   /* X4's setpoint update as the hook sees it: the controller became active -> 0 */
    ++test_ctls.calls;
    test_ctls.client = client;
    if (test_ctls.write) {
        test_ctls.value = 0.0f;
    }
}
static void test_ctls_setter(void *input, unsigned char value) {
    ((unsigned char *)input)[CTLS_ACTIVE] = value;
}
static void test_ctls_shape(void *controller, float *request, float max,
                            float exponent) {   /* X4's input shaping: rounds by max */
    ++test_ctls.shapes;
    if (((unsigned char *)controller)[CTLS_SHAPE_FLAG]) {
        *request = nextafterf(*request, max) * exponent;
    }
}
