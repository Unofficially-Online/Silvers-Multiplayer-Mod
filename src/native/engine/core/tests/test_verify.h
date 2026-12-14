/* verify (core/gate/verify.h): the test program is no X4 build. x4_select_running leaves the build row as it
 * was; verify takes the running executable as the image and refuses it. The image and row come back. */
static void test_verify(void) {
    unsigned char *const saved_image = image;
    const unsigned saved_build = x4_build;
    x4_select_running();
    assert(x4_build == saved_build);
    assert(!verify() && x4_build == saved_build);
    assert((uintptr_t)image == (uintptr_t)GetModuleHandleW(NULL));
    image = saved_image;
    x4_build = saved_build;
    printf("x4 verify: an executable of no X4 build is refused, its build row left PASS\n");
}
