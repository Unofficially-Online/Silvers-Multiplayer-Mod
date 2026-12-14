/* Gate, part: verify X4: the executable on disk, the running build's row, the frame call's and FrameTick's
 * pins. */
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (verify_check) */
/* The executable on disk: its size and SHA-256 are the running build's. */
static int file_ok(void) {
    WCHAR path[32768];
    DWORD n = GetModuleFileNameW(NULL, path, 32768), got;
    if (!n || n >= 32768) {
        return 0;
    }
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                           NULL);
    if (f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    LARGE_INTEGER size;
    BCRYPT_ALG_HANDLE a = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    unsigned char buffer[65536], raw[32];
    char hex[65];
    int ok = 0;
    if (!GetFileSizeEx(f, &size) || (unsigned long long)size.QuadPart != x4_builds[x4_build].size) {
        goto done;
    }
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0 ||
        BCryptCreateHash(a, &h, NULL, 0, NULL, 0, 0) < 0) {
        goto done;
    }
    for (;;) {
        if (!ReadFile(f, buffer, sizeof(buffer), &got, NULL)) {
            goto done;
        }
        if (!got) {
            break;
        }
        if (BCryptHashData(h, buffer, got, 0) < 0) {
            goto done;
        }
    }
    if (BCryptFinishHash(h, raw, 32, 0) < 0) {
        goto done;
    }
    hex32(raw, hex);
    ok = strcmp(hex, EXE_SHA) == 0;
done:
    if (h) {
        BCryptDestroyHash(h);
    }
    if (a) {
        BCryptCloseAlgorithmProvider(a, 0);
    }
    CloseHandle(f);
    return ok;
}
/* The running build by its PE timestamp and image size, at the DLL's load: features armed early use it.
 * verify() checks it in full; an unknown executable stays on the 9.00 row, whose pins refuse all features. */
static void x4_select_running(void) {
    const unsigned char *running = (const unsigned char *)GetModuleHandleW(NULL);
    const IMAGE_DOS_HEADER *d = (const IMAGE_DOS_HEADER *)running;
    if (!running || d->e_magic != IMAGE_DOS_SIGNATURE || d->e_lfanew < 0 || d->e_lfanew > 4096) {
        return;
    }
    const IMAGE_NT_HEADERS64 *n = (const IMAGE_NT_HEADERS64 *)(running + d->e_lfanew);
    if (n->Signature != IMAGE_NT_SIGNATURE || n->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) {
        return;
    }
    for (unsigned i = 0; i < X4_BUILDS; i++) {
        if (n->FileHeader.TimeDateStamp == x4_builds[i].timestamp &&
            n->OptionalHeader.SizeOfImage == x4_builds[i].image_size) {
            x4_build = i;
        }
    }
}
/* At the start: the build by its PE timestamp, image size, file size and SHA-256, the frame call's pins. */
static int verify(void) {
    image = (unsigned char *)GetModuleHandleW(NULL);
    IMAGE_DOS_HEADER *d = (IMAGE_DOS_HEADER *)image;
    if (d->e_magic != IMAGE_DOS_SIGNATURE || d->e_lfanew < 0 || d->e_lfanew > 4096) {
        return 0;
    }
    IMAGE_NT_HEADERS64 *n = (IMAGE_NT_HEADERS64 *)(X4P(d->e_lfanew));
    if (n->Signature != IMAGE_NT_SIGNATURE || n->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) {
        return 0;
    }
    /* Any other executable is refused. */
    unsigned which = X4_BUILDS;
    for (unsigned i = 0; i < X4_BUILDS; i++) {
        if (n->FileHeader.TimeDateStamp == x4_builds[i].timestamp) {
            which = i;
        }
    }
    if (which == X4_BUILDS || n->OptionalHeader.SizeOfImage != x4_builds[which].image_size) {
        return 0;
    }
    x4_build = which;
    if (!file_ok()) {
        x4_build = 0;
        return 0;
    }
    return hash_ok(X4P(0x12ae9c7), 24, CALL_SHA) && hash_ok(X4P(TICK_RVA), 32, TICK_SHA);
}
#endif
