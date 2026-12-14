/* Join part: file read, write and hash. Included by session/join/join.h only. */

#ifndef X4MP_RUST_JOIN /* the part's C; Rust: src/native/rust/engine */

/* ---- Files: UTF-8 paths from Lua ---- */

static int join_wide(const char *utf8, WCHAR *out, size_t cap) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, out, (int)cap);
    return n > 0 && (size_t)n < cap;
}
/* A save file's SHA-256, on the thread that made the save. BCrypt's SHA-256 when it opens, the portable one
 * otherwise: the portable routine held the step longer on a raw save than the compression it saves. */
static int join_file_sha(const WCHAR *path, unsigned char sha[32], uint64_t *bytes) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0) {
        algorithm = NULL;
    }
    if (algorithm && BCryptCreateHash(algorithm, &hash, NULL, 0, NULL, 0, 0) < 0) {
        hash = NULL;
    }
    lockstep_sha256_ctx c;
    lockstep_sha256_init(&c);
    const DWORD chunk = 4u << 20;
    unsigned char *buffer = malloc(chunk);
    DWORD got = 0;
    int ok = buffer != NULL;
    *bytes = 0;
    while (ok) {
        if (!ReadFile(f, buffer, chunk, &got, NULL)) {
            ok = 0;
            break;
        }
        if (!got) {
            break;
        }
        if (hash) {
            ok = BCryptHashData(hash, buffer, got, 0) >= 0;
        } else {
            lockstep_sha256_update(&c, buffer, got);
        }
        *bytes += got;
    }
    free(buffer);
    CloseHandle(f);
    if (ok) {
        if (hash) {
            ok = BCryptFinishHash(hash, sha, 32, 0) >= 0;
        } else {
            lockstep_sha256_final(&c, sha);
        }
    }
    if (hash) {
        BCryptDestroyHash(hash);
    }
    if (algorithm) {
        BCryptCloseAlgorithmProvider(algorithm, 0);
    }
    return ok;
}
static int join_file_read(const WCHAR *path, unsigned char **data, size_t *size) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                           NULL);
    LARGE_INTEGER s;
    *data = NULL;
    if (f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    if (!GetFileSizeEx(f, &s) || s.QuadPart <= 0 || s.QuadPart > (LONGLONG)1 << 31) {
        CloseHandle(f);
        return 0;
    }
    unsigned char *p = malloc((size_t)s.QuadPart);
    size_t at = 0;
    int ok = p != NULL;
    while (ok && at < (size_t)s.QuadPart) {
        DWORD got = 0;
        if (!ReadFile(f, p + at, (DWORD)((size_t)s.QuadPart - at), &got, NULL) || !got) {
            ok = 0;
        }
        at += got;
    }
    CloseHandle(f);
    if (!ok) {
        free(p);
        return 0;
    }
    *data = p;
    *size = at;
    return 1;
}
static int join_file_write(const WCHAR *path, const unsigned char *data, size_t size) {
    WCHAR temp[MAX_PATH + 8];
    if (wcslen(path) + 5 >= MAX_PATH + 8) {
        return 0;
    }
    wcscpy(temp, path);
    wcscat(temp, L".tmp");
    HANDLE f = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    size_t at = 0;
    int ok = 1;
    while (ok && at < size) {
        DWORD put = 0;
        if (!WriteFile(f, data + at, (DWORD)(size - at > (1u << 30) ? (1u << 30) : size - at), &put, NULL) ||
            !put) {
            ok = 0;
        }
        at += put;
    }
    ok = FlushFileBuffers(f) && ok;
    CloseHandle(f);
    return ok && MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
#endif /* X4MP_RUST_JOIN */
