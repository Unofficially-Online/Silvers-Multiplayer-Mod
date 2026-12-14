/* Keep the caller address at the same Windows entry point even when the policy is in Rust. */
static BOOL WINAPI code_protect(LPVOID address, SIZE_T size, DWORD protect, PDWORD old) {
    return cprot_apply(address, size, protect, old, (uintptr_t)__builtin_return_address(0));
}
