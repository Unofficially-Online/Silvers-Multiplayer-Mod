/* lockstep_ui_keys.h: the chat key's state only in the foreground window, its bits as GetAsyncKeyState gives them. */
static SHORT test_ui_key_value;
static int test_ui_key_asked;
static SHORT WINAPI test_ui_key_fn(int vk) {test_ui_key_asked=vk;return test_ui_key_value;}
static void test_ui_keys(void) {
    ui_key_override=test_ui_key_fn;
    ui_key_foreground_override=1;
    test_ui_key_value=(SHORT)0x8000;assert(ui_key_state(0xbf)==0x8000 && test_ui_key_asked==0xbf);
    test_ui_key_value=1;assert(ui_key_state(0xbf)==1);
    test_ui_key_value=(SHORT)0x8001;assert(ui_key_state(0x11)==0x8001 && test_ui_key_asked==0x11);
    test_ui_key_asked=0;ui_key_foreground_override=-1;test_ui_key_value=(SHORT)0x8000;
    assert(ui_key_state(0xbf)==0 && test_ui_key_asked==0);   /* another window has the focus: not even asked */
    assert(ui_key_state(0)==-1 && ui_key_state(255)==-1);
    ui_key_override=NULL;ui_key_foreground_override=0;
    puts("ui keys: foreground only, GetAsyncKeyState bits, range PASS");
}
