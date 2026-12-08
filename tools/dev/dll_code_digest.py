"""The digest of a gate DLL without its build stamp: ties a DLL built elsewhere (a GitHub runner) to the one tested here.

    python tools/dev/dll_code_digest.py DLL [DLL ...]          'DLL <sha256>, without its build stamp <digest>' (16 hex each)
    python tools/dev/dll_code_digest.py --full DLL              the same with all 64 hex digits
    python tools/dev/dll_code_digest.py --expect HEX DLL        exit 1 unless the digest without the stamp starts with HEX
    python tools/dev/dll_code_digest.py --same A.dll B.dll      exit 1 unless both have one digest without the stamp

No two builds of the gate DLL are byte-identical, two on one PC in one folder neither: lld writes a build stamp, 16
bytes, the PDB signature (a hash of the PDB, which records the absolute paths of the sources, the zig caches and the
compiler's command lines) and the time stamps derived from it. Every other byte (headers, code, data, unwind tables,
relocations) is the same on every machine with the pinned Zig 0.15.2: the gate embeds no source path, and zig cc
-target builds for the baseline x86-64 CPU. So the digest below is the same for every build of one tree, and differs
when any code or data does. The build pool prints the same pair after each build ('DLL ..., without its build stamp
...'); the release workflow (.github/workflows/release.yml) checks its DLL against the one whose gate tests ran.
Exit codes: 0 the check passed (or none was asked), 1 a different digest, 2 a file that is missing or no PE file.
"""
import argparse
import hashlib
import re
import struct
import sys
from pathlib import Path

HEX_PREFIX = re.compile(r'[0-9a-f]{12,64}')
SHOWN = 16      # hex digits in the short form, as the build pool prints them


def stamp_free_digest(data):
    """sha256 of a PE file (DLL, exe) with its build stamp blanked: the COFF header's TimeDateStamp and CheckSum, each
    debug directory entry's TimeDateStamp, the CodeView (RSDS) signature and a REPRO entry's hash. lld derives them from
    the PDB, which records the absolute paths of the sources, the zig caches and the compiler's command lines, so they
    differ from build to build, on one machine too; every other byte (headers, code, data, unwind tables, relocations)
    is in the digest. None when data is no PE file."""
    d = bytearray(data)
    try:
        pe = struct.unpack_from('<I', d, 0x3c)[0]
        if d[pe:pe + 4] != b'PE\0\0':
            return None
        count, = struct.unpack_from('<H', d, pe + 6)
        opt_size, = struct.unpack_from('<H', d, pe + 20)
        opt = pe + 24
        magic, = struct.unpack_from('<H', d, opt)
        dirs = opt + (112 if magic == 0x20b else 96)
        ndirs, = struct.unpack_from('<I', d, dirs - 4)
        d[pe + 8:pe + 12] = bytes(4)
        d[opt + 64:opt + 68] = bytes(4)
        sections = []
        for i in range(count):
            vsize, va, rsize, rptr = struct.unpack_from('<IIII', d, opt + opt_size + 40 * i + 8)
            sections.append((va, max(vsize, rsize), rptr))
        if ndirs > 6:
            rva, size = struct.unpack_from('<II', d, dirs + 8 * 6)
            at = next((rptr + rva - va for va, span, rptr in sections if size and va <= rva < va + span), None)
            for e in range(at, at + size - 27, 28) if at is not None else ():
                d[e + 4:e + 8] = bytes(4)
                kind, length, _, ptr = struct.unpack_from('<IIII', d, e + 12)
                if kind == 2 and d[ptr:ptr + 4] == b'RSDS':
                    d[ptr + 4:ptr + 20] = bytes(16)
                elif kind == 16 and length:
                    d[ptr:ptr + length] = bytes(length)
    except struct.error:
        return None
    return hashlib.sha256(bytes(d)).hexdigest()


def digests(path):
    """(sha256, digest without the build stamp) of a file; SystemExit(2) when it is missing or no PE file."""
    try:
        data = Path(path).read_bytes()
    except OSError as error:
        raise SystemExit(f'{path}: {error.strerror or error}') from None
    code = stamp_free_digest(data)
    if code is None:
        raise SystemExit(f'{path}: no PE file')
    return hashlib.sha256(data).hexdigest(), code


def note(sha, code, full=False):
    width = 64 if full else SHOWN
    return f'DLL {sha[:width]}, without its build stamp {code[:width]}'


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n', 1)[0])
    parser.add_argument('dll', nargs='+', type=Path)
    parser.add_argument('--full', action='store_true', help='all 64 hex digits')
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--expect', metavar='HEX', help='the digest without the stamp (at least its first 12 hex digits)')
    group.add_argument('--same', action='store_true', help='all DLLs have one digest without the stamp')
    args = parser.parse_args(argv)
    expect = args.expect.strip().lower() if args.expect is not None else None
    if expect is not None and not HEX_PREFIX.fullmatch(expect):
        parser.error(f'--expect {args.expect!r}: 12 to 64 hex digits')
    if args.same and len(args.dll) < 2:
        parser.error('--same: two DLLs or more')
    try:
        found = [(path, *digests(path)) for path in args.dll]
    except SystemExit as error:
        print(error, file=sys.stderr)
        return 2
    for path, sha, code in found:
        print(note(sha, code, args.full) + (f'  {path}' if len(found) > 1 else ''))
    if expect is not None:
        wrong = [(path, code) for path, _, code in found if not code.startswith(expect)]
        for path, code in wrong:
            print(f'{path}: without its build stamp {code[:max(len(expect), SHOWN)]}, expected {expect}: '
                  'not the code that was tested', file=sys.stderr)
        return 1 if wrong else 0
    if args.same:
        if len({code for _, _, code in found}) == 1:
            print('the same apart from the build stamp')
            return 0
        print('different code or data (not only the build stamp)', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
