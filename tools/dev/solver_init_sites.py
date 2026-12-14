"""The solver init's allocation sites (determinism/flight/solver_init_sites.h): check every row against X4 9.00, and
list the allocation sites the image holds.

    python tools/dev/solver_init_sites.py --image <9.00 X4.exe>            check every row; exit 1 on a bad one
    python tools/dev/solver_init_sites.py --image <9.00 X4.exe> --scan     also list the image's allocation calls
                                                                           with a constant size the table lacks

A row is {call, alloc, ctor, size, window, wsize, cat, sha}: the size load `mov ecx, size` at `window` (an in-place
solver's window starts at its lea rcx instead), the
allocation `call 0x14b7140` at `alloc` (0: an in-place solver, whose call is the constructor's), the first call
after it with the block in rcx at `call` (to `ctor`; an inline block, cat 7, has call = alloc and ctor 0), and the
SHA-256 of the `wsize` bytes from the size load to the end of that call. The check proves each of these in the
image, the order (sorted by call, one row per call) and that the window ends at the call's end. Which allocations
the solver init zero-fills (the table's selection and its families) came from a run-time audit of the blocks X4
allocates in a session; --scan lists the candidates an X4 update adds or moves, for that audit to look at. A later
build needs nothing here: tools/dev/x4_build_table.py maps and proves every row's window like any pin.
"""
import argparse
import hashlib
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import gen_rust_tables  # noqa: E402
import x4_facts  # noqa: E402

TABLE = ROOT / 'src/native/engine/determinism/flight/solver_init_sites.h'
ALLOCATE = 0x14b7140   # the allocation function the sites call (X4's operator new with its pool)
ROW = re.compile(r'\{0x([0-9a-f]+)u,0x([0-9a-f]+)u,0x([0-9a-f]+)u,0x([0-9a-f]+)u,0x([0-9a-f]+)u,(\d+),(\d+),'
                 r'"([0-9a-f]{64})"\}')


def rows():
    text = TABLE.read_text(encoding='utf-8')
    count = int(re.search(r'#define SINIT_SITES (\d+)u', text).group(1))
    out = [dict(call=int(a, 16), alloc=int(b, 16), ctor=int(c, 16), size=int(d, 16), window=int(e, 16),
                wsize=int(f), cat=int(g), sha=h) for a, b, c, d, e, f, g, h in ROW.findall(text)]
    if len(out) != count:
        raise SystemExit(f'{TABLE.name}: {len(out)} rows read, {count} declared')
    return out


def call_target(img, at):
    """The target of a call rel32 at `at`, or None."""
    if img[at] != 0xe8:
        return None
    return at + 5 + struct.unpack_from('<i', img, at + 1)[0]


def check(image):
    img = image.img
    problems = []
    last = -1
    for r in rows():
        where = f'call {r["call"]:#x}'
        if r['call'] <= last:
            problems.append(f'{where}: not sorted by call or twice')
        last = r['call']
        window = img[r['window']:r['window'] + r['wsize']]
        if hashlib.sha256(window).hexdigest() != r['sha']:
            problems.append(f'{where}: the window {r["window"]:#x}+{r["wsize"]} does not hash to its row')
        if r['window'] + r['wsize'] != r['call'] + 5:
            problems.append(f'{where}: the window does not end with the call')
        if r['alloc'] and (img[r['window']] != 0xb9 or struct.unpack_from('<I', img, r['window'] + 1)[0] != r['size']):
            problems.append(f'{where}: no mov ecx, {r["size"]:#x} at {r["window"]:#x}')
        if r['alloc'] and call_target(img, r['alloc']) != ALLOCATE:
            problems.append(f'{where}: {r["alloc"]:#x} is no call of the allocation {ALLOCATE:#x}')
        if r['cat'] == 7:
            if r['call'] != r['alloc'] or r['ctor']:
                problems.append(f'{where}: an inline block has call = alloc and no constructor')
        elif call_target(img, r['call']) != r['ctor']:
            problems.append(f'{where}: the call does not go to {r["ctor"]:#x}')
        if not r['alloc'] and r['cat'] != 6:
            problems.append(f'{where}: no allocation call outside the in-place motion solvers (cat 6)')
    return problems


def scan(image, known):
    """Every call of the allocation with `mov ecx, imm32` in the 0x30 bytes before it, as (alloc, size)."""
    img = image.img
    start, end = image.text
    target = ALLOCATE
    out = []
    at = start
    while True:
        at = img.find(b'\xe8', at, end - 5)
        if at < 0:
            break
        if call_target(img, at) == target and at not in known:
            for back in range(5, 0x30):
                s = at - back
                if img[s] == 0xb9:
                    out.append((at, struct.unpack_from('<I', img, s + 1)[0]))
                    break
        at += 1
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--image', required=True, type=Path, help='the X4 9.00 X4.exe (read only)')
    ap.add_argument('--scan', action='store_true', help="list the image's allocation calls the table lacks")
    ap.add_argument('--write-rust', action='store_true',
                    help='refresh the Rust table after a successful check instead of checking its freshness')
    a = ap.parse_args(argv)
    image = x4_facts.Image(a.image)
    problems = check(image)
    for x in problems:
        print(x)
    table = rows()
    print(f'{len(table)} rows checked, {len(problems)} problems')
    if a.scan:
        known = {r['alloc'] for r in table}
        found = scan(image, known)
        for alloc, size in found:
            print(f'candidate: allocation {alloc:#x} size {size:#x}')
        print(f'{len(found)} allocation calls with a constant size outside the table')
    if problems:
        return 1
    return 0 if gen_rust_tables.sync(TABLE, check=not a.write_rust) else 1


if __name__ == '__main__':
    sys.exit(main())
