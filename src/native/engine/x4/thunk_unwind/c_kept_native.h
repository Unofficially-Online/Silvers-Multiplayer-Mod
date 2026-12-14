static int thunk_unwind_prepare(unsigned offset) {
    return thunk_unwind_prepare_using(offset, RtlAddFunctionTable);
}
