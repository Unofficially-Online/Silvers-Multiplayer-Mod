"""How close each function of a Lua file is to LuaJIT's hard limits for one function.

  python tools/dev/lua_limits.py [file ...] [--all]

LuaJIT refuses to LOAD a whole file when one function passes one of these (lj_def.h, lj_parse.c); the probe then does
not run at all and no session starts. Measured from the compiled file (lupa's LuaJIT: jit.util and string.dump):

  upvalues     60      "function at line N has more than 60 upvalues"
  locals       200     "function at line N has more than 200 local variables" (live at one point, for-loop helpers
                       included; the main chunk's top-level locals count here too)
  constants    65536   "function at line N has more than 65536 constants" (strings, numbers, tables, functions)
  stack slots  250     "function or expression needs too many registers"
  bytecodes    32767   a jump spans at most 32767 instructions: "control structure too long", and a function with a
                       return before its first inner function copies every return to its end: "function too long
                       for return fixup" once the function is longer than that (frame() hit this on 9 Dec 2026).
                       The count of instructions is the safe measure (the longest jump is reported too).

The test tests/test_native_gate_probe_limits.py fails when a function of the probe is within its margin of a limit
and says which function, which limit and what to do.
"""
import argparse
from pathlib import Path
import re
import sys

from lupa.luajit21 import LuaRuntime

LIMITS = {'upvalues': 60, 'locals': 200, 'constants': 65536, 'slots': 250, 'bytecodes': 32767}

_WALK = r'''
return function(src,name)
 local util=require('jit.util')
 local f,err=loadstring(src,name)
 if not f then return nil,err end
 local rows={}
 local function walk(fn)
  local fi=util.funcinfo(fn)
  local jump=0
  for pc=0,fi.bytecodes-1 do
   local ins,m=util.funcbc(fn,pc)
   if ins and bit.band(m,0x780)==0x680 then  -- operand D is a jump (BCMjump=13, bits 7..10 of the mode)
    local d=math.abs(bit.rshift(ins,16)-0x8000)
    if d>jump then jump=d end
   end
  end
  rows[#rows+1]={fi.linedefined,fi.lastlinedefined,fi.bytecodes,fi.upvalues,fi.gcconsts+fi.nconsts,fi.stackslots,jump}
  for n=-1,-1e9,-1 do
   local k=util.funck(fn,n)
   if k==nil then break end
   if type(k)=='proto' then walk(k) end
  end
 end
 walk(f)
 return rows,string.dump(f)
end
'''


def _uleb(b, i):
    v = shift = 0
    while True:
        c = b[i]; i += 1
        v |= (c & 0x7f) << shift; shift += 7
        if c < 0x80:
            return v, i


def _max_live_locals(dump):
    """{firstline: most locals live at one instruction} from a string.dump with debug info (lj_bcwrite.c layout)."""
    assert dump[:3] == b'\x1bLJ', 'not a LuaJIT dump'
    i = 4
    flags, i = _uleb(dump, i)
    if not flags & 2:  # not stripped: the chunk name
        n, i = _uleb(dump, i); i += n
    out = {}
    while True:
        size, i = _uleb(dump, i)
        if size == 0:
            break
        p, end = i, i + size
        sizeuv = dump[p+3]; p += 4
        _, p = _uleb(dump, p); _, p = _uleb(dump, p)  # sizekgc, sizekn
        sizebc, p = _uleb(dump, p)
        sizedbg, p = _uleb(dump, p)
        if sizedbg:
            firstline, p = _uleb(dump, p)
            numline, p = _uleb(dump, p)
            d = end - sizedbg
            d += sizebc * (1 if numline < 256 else 2 if numline < 65536 else 4)  # line info
            for _ in range(sizeuv):  # upvalue names
                d = dump.index(b'\0', d) + 1
            events, pc = [], 0
            while dump[d] != 0:  # variable names with [startpc, endpc)
                d = d + 1 if dump[d] < 7 else dump.index(b'\0', d) + 1
                delta, d = _uleb(dump, d); pc += delta
                length, d = _uleb(dump, d)
                events += [(pc, 1), (pc + length, -1)]
            live = most = 0
            for _, step in sorted(events, key=lambda e: (e[0], e[1])):
                live += step; most = max(most, live)
            out[firstline] = max(out.get(firstline, 0), most)
        i = end
    return out


_NAME = (re.compile(r'^\s*local\s+function\s+([\w.:]+)'), re.compile(r'^\s*function\s+([\w.:]+)'),
         re.compile(r'([\w.\[\]\'"]+)\s*=\s*function\b'), re.compile(r'local\s+([\w]+)\s*=\s*\(?function\b'))


def _name(lines, line):
    if line == 0:
        return 'main chunk'
    text = lines[line-1] if line <= len(lines) else ''
    for pattern in _NAME:
        m = pattern.search(text)
        if m:
            return m.group(1) + '()'
    return 'function at line %d' % line


def measure(source, chunkname='=probe'):
    """One dict a function: name, line, last, and the count for each of LIMITS (plus 'jump', the longest jump)."""
    lua = LuaRuntime(encoding=None)
    rows, dump = lua.execute(_WALK)(source.encode('utf-8'), chunkname.encode())
    if rows is None:
        raise SyntaxError(dump.decode('utf-8', 'replace'))
    locals_at = _max_live_locals(bytes(dump))
    lines = source.split('\n')
    out = []
    for r in rows.values():
        line, last, bc, uv, k, slots, jump = (int(x) for x in r.values())
        out.append(dict(name=_name(lines, line), line=line, last=last, bytecodes=bc, upvalues=uv, constants=k,
                        slots=slots, locals=locals_at.get(line, 0), jump=jump))
    return out


def worst(rows, margin):
    """(function, limit, count) for every count at or above (1 - margin) of its limit, the closest first."""
    hits = []
    for r in rows:
        for key, limit in LIMITS.items():
            if r[key] >= limit * (1 - margin):
                hits.append((r[key] / limit, r, key))
    return [(r, key, r[key]) for _, r, key in sorted(hits, key=lambda h: -h[0])]


def table(rows, top=12):
    def share(r):
        return max(r[k] / v for k, v in LIMITS.items())
    head = '%-34s %6s %6s  %9s %8s %6s %9s %5s  %s' % ('function', 'line', 'last', 'bytecodes', 'upvalues', 'locals',
                                                       'constants', 'slots', 'closest')
    out = [head, '%-34s %6s %6s  %9d %8d %6d %9d %5d' % ('LuaJIT limit', '', '', LIMITS['bytecodes'], LIMITS['upvalues'],
                                                          LIMITS['locals'], LIMITS['constants'], LIMITS['slots'])]
    for r in sorted(rows, key=lambda r: -share(r))[:top]:
        key = max(LIMITS, key=lambda k: r[k] / LIMITS[k])
        out.append('%-34s %6d %6d  %9d %8d %6d %9d %5d  %s %d%%' % (r['name'][:34], r['line'], r['last'], r['bytecodes'],
                   r['upvalues'], r['locals'], r['constants'], r['slots'], key, round(100 * r[key] / LIMITS[key])))
    return '\n'.join(out)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    root = Path(__file__).resolve().parents[2]
    p.add_argument('files', nargs='*', default=[str(root/'tools/dev/native_gate_probe.lua')])
    p.add_argument('--all', action='store_true', help='every function, not the twelve closest')
    args = p.parse_args(argv)
    for f in args.files:
        rows = measure(Path(f).read_text(encoding='utf-8'), '@'+Path(f).name)
        print(f)
        print(table(rows, len(rows) if args.all else 12))
    return 0


if __name__ == '__main__':
    sys.exit(main())
