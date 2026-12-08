"""What the tools that read the native sources as text find in a module, before and after a reshape.

    python tools/dev/native_scan_check.py --image X4.exe --base REV --old OLD_PATH [OLD_PATH ...] --new NEW_PATH [...]
    python tools/dev/native_scan_check.py --image X4.exe --base REV --tree

With --tree, every source the scanners read (the engine's modules, the gate, the x4 library) at REV against the
working tree: for a change that moves facts between files (a module's numbers into x4/).

OLD_PATHs are read from git at REV, NEW_PATHs from the working tree (paths from the repository root). Runs
tools/dev/x4_build_table.py (pins, byte literals, image constants) and tools/dev/lockstep_linux_map.py (pin rows,
image references) on both sets, with the macros of every other module of the working tree, and prints what differs
(file names and line numbers ignored). Exit 1 when anything differs: a text-only reshape must leave them equal
(docs/NATIVE-SOURCE-LAYOUT.md, proofs). The image is the pinned X4 9.00 X4.exe (read only)."""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import x4_build_map as M  # noqa: E402
import x4_build_table as T  # noqa: E402
import lockstep_linux_map as L  # noqa: E402
import native_tree as N  # noqa: E402


def scan(files, others, image):
    macros = L.collect_macros([T.stripped(f) for f in files + others])
    pins, rest = T.find_pins(files, image, macros)
    found = dict(
        pins=sorted((sha, rva, n) for sha, (rva, n, _where) in pins.items()),
        unproven_pins=sorted(rest),
        byte_literals=sorted({(a, bytes(b).hex(), strict) for a, b, _w, strict in T.find_byte_literals(files, image, macros)}),
        image_constants=sorted(T.gate_constants(files, macros, 0x1000, image.image_size)))
    pin_rows, refs, unresolved = L.extract_sites(files)
    found['pin_rows'] = sorted((r['kind'], r['rva'], r['length'], r['sha256']) for r in pin_rows)
    found['image_refs'] = sorted((r['kind'], r['rva']) for r in refs)
    found['unresolved'] = sorted((r['kind'], r['expr']) for r in unresolved)
    return found


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--image', required=True, type=Path)
    ap.add_argument('--base', required=True)
    ap.add_argument('--old', nargs='+')
    ap.add_argument('--new', nargs='+')
    ap.add_argument('--tree', action='store_true')
    args = ap.parse_args()
    if not args.tree and not (args.old and args.new):
        ap.error('--old and --new, or --tree')
    image = M.Image(args.image)
    if args.tree:
        with tempfile.TemporaryDirectory() as tmp:
            archive = subprocess.run(['git', '-C', str(ROOT), 'archive', args.base, 'src/native'], capture_output=True,
                                     check=True).stdout
            subprocess.run(['tar', '-x', '-C', tmp], input=archive, check=True)
            base_files = [f for f in L.gate_files(Path(tmp) / 'src/native/engine') if f.name not in ('lockstep_build_table.h', 'build_table.h')]
            before = scan(base_files, [], image)
        after = scan([f for f in L.gate_files(ROOT / 'src/native/engine') if f.name not in ('lockstep_build_table.h', 'build_table.h')], [],
                     image)
        return report(before, after)
    new_files = [ROOT / p for p in args.new]
    names = {p.name for p in new_files} | {Path(p).name for p in args.old}
    engine = ROOT / 'src/native/engine'
    others = [p for p in N.module_headers(engine) if p.name not in names and N.relative(p, engine) != 'x4/build_table.h']
    with tempfile.TemporaryDirectory() as tmp:
        old_files = []
        for p in args.old:
            text = subprocess.run(['git', '-C', str(ROOT), 'show', f'{args.base}:{p}'], capture_output=True, check=True).stdout
            out = Path(tmp) / Path(p).name
            out.write_bytes(text)
            old_files.append(out)
        before = scan(old_files, others, image)
    after = scan(new_files, others, image)
    return report(before, after)


def report(before, after):
    differ = 0
    for key in before:
        same = before[key] == after[key]
        differ += not same
        print(f'{key:16} before {len(before[key]):4}  after {len(after[key]):4}  {"same" if same else "DIFFERENT"}')
        if not same:
            print('    only before:', [x for x in before[key] if x not in after[key]][:20])
            print('    only after: ', [x for x in after[key] if x not in before[key]][:20])
    return 1 if differ else 0


if __name__ == '__main__':
    sys.exit(main())
