/* Mass traffic, part: the name of the calling thread, cached in C TLS. */

static int mt_on_region_thread(void) {
    if (mt_region_self < 0) {
        typedef LONG(WINAPI * name_fn)(HANDLE, PWSTR *);
        name_fn describe =
                (name_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription");
        PWSTR name = NULL;
        mt_region_self = describe && describe(GetCurrentThread(), &name) >= 0 && name &&
                         !wcscmp(name, mt_region.thread);
        if (name) {
            LocalFree(name);
        }
    }
    return mt_region_self;
}
