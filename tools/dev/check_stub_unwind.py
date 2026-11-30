"""List every call on the gate's stub pages whose return address has no unwind entry (lockstep_unwind.h).

A session with native_gate_unwind_audit=true writes, at tick 300, every committed private executable region of the X4
process (the stub pages near the image, the thunk page; regions above 1 MB left out) as UNWIND_AUDIT rows: the bytes and,
per byte, whether an RtlAddFunctionTable entry covers it, and the gate's own entries as UNWIND_ROW rows. This disassembles
each region (capstone, linear sweep, resynchronised at int3 padding) and reports:
  - every call whose return address no entry covers (a stack walk through it from inside its callee stops there);
  - per region the gate's entries over it (which module it is).
A stub that only jumps (a tail call to the gate's function) needs no entry: its callee returns to X4 directly.

  python tools/dev/check_stub_unwind.py <probe log> [--all]
Exit 1 when an uncovered call is found in a region that holds a gate entry or jumps into the image (a stub page).
"""
import argparse
import re
import sys

ROW = re.compile(r'UNWIND_AUDIT region=(\d+) base=image([+-][0-9a-f]+) size=(0x[0-9a-f]+) protect=(0x[0-9a-f]+) at=(0x[0-9a-f]+|0) '
                 r'bytes=([0-9a-f]*) cover=(\S*)')
ENTRY = re.compile(r'UNWIND_ROW index=(\d+) name=(.*?) added=(\d) at=image([+-][0-9a-f]+) size=(0x[0-9a-f]+|0) site=(0x[0-9a-f]+|0)')


def parse(path):
    regions, entries = {}, []
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            m = ROW.search(line)
            if m:
                r = int(m.group(1))
                reg = regions.setdefault(r, {'base': int(m.group(2), 16), 'size': int(m.group(3), 16), 'protect': m.group(4),
                                             'bytes': {}, 'cover': {}})
                at = int(m.group(5), 16)
                data = bytes.fromhex(m.group(6))
                reg['bytes'][at] = data
                reg['cover'][at] = m.group(7)
                continue
            m = ENTRY.search(line)
            if m and m.group(3) == '1':
                entries.append({'name': m.group(2), 'at': int(m.group(4), 16), 'size': int(m.group(5), 16), 'site': int(m.group(6), 16)})
    for reg in regions.values():
        reg['data'] = b''.join(reg['bytes'][k] for k in sorted(reg['bytes']))
        reg['map'] = ''.join(reg['cover'][k] for k in sorted(reg['cover']))
    return regions, entries


def disassemble(data):
    import capstone
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = False
    at = 0
    while at < len(data):
        if data[at] == 0xcc:
            at += 1
            continue
        moved = False
        for ins in md.disasm(data[at:], at):
            if ins.bytes[0] == 0xcc:
                at = ins.address
                moved = True
                break
            yield ins
            at = ins.address+ins.size
            moved = True
            if ins.mnemonic in ('jmp', 'ret') and ins.op_str.startswith('qword ptr [rip]'):
                at += 8   # jmp [rip] with its absolute address behind it
                break
        if not moved:
            at += 1


def main_args(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('log')
    p.add_argument('--all', action='store_true', help='list the covered calls too')
    args = p.parse_args(argv)
    regions, entries = parse(args.log)
    if not regions:
        print('no UNWIND_AUDIT rows (native_gate_unwind_audit=true, a Windows client, tick 300 reached?)')
        return 2
    bad = 0
    for r in sorted(regions):
        reg = regions[r]
        data, cover, base = reg['data'], reg['map'], reg['base']
        names = sorted({e['name'] for e in entries if base <= e['at'] < base+reg['size']})
        calls, uncovered = 0, []
        for ins in disassemble(data):
            if ins.mnemonic != 'call':
                continue
            ret = ins.address+ins.size
            calls += 1
            mark = cover[ret] if ret < len(cover) else '?'
            if mark == '.' or mark == '?':
                uncovered.append((ins.address, ins.mnemonic+' '+ins.op_str, data[ins.address:ret].hex()))
            elif args.all:
                print(f'  region {r} +{ins.address:#x}: {ins.mnemonic} {ins.op_str} (covered {mark})')
        stub_page = bool(names) or abs(base) < 0x80000000
        head = (f'region {r} image{base:+#x} size {reg["size"]:#x} {reg["protect"]}: {calls} calls, {len(uncovered)} without an entry; '
                f'entries: {", ".join(names) or "-"}')
        print(head)
        for at, text, raw in uncovered:
            print(f'  UNCOVERED +{at:#x}: {text} ({raw})')
        if uncovered and stub_page:
            bad += len(uncovered)
    print(f'{len(regions)} regions, {len(entries)} gate entries; {bad} uncovered calls on stub pages')
    return 1 if bad else 0


def main():
    return main_args(sys.argv[1:])


if __name__ == '__main__':
    sys.exit(main())
