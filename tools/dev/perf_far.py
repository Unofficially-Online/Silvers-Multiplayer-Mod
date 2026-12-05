"""What the players' surroundings cost: steps per second, the step's parts and the universe by attention level, per phase
of a run whose players move apart and together (action_tests.py perffar; any run with the rows below).

    python tools/dev/perf_far.py ids SAVE [--json OUT]            sectors and stations of a session save (saved IDs)
    python tools/dev/perf_far.py report RUN [--save SAVE] [--exe X4.exe] [--phases NAME:FIRST-LAST,...] [--json OUT]
    python tools/dev/perf_far.py compare BEFORE.json AFTER.json   two reports side by side

Rows read from each clientK/engine-output.log of the run (the keys that write them):
  FRAME_TIMING              every tick (native_gate_frame_timing): the simulation thread's step sim_us, the gate's work
                            before it pre_us, the wait for the relay's permit wait_us
  SAMPLE_PROFILE_ROW_AT     every N ticks (native_gate_sample_profile + native_gate_sample_profile_rows): the sampler's
                            running totals; a phase's share of each engine function is the difference of two of them
  ATTENTION_CENSUS(_ROW)    every N ticks (native_gate_attention_census): live components by attention level, by class
                            and by sector
and the relay's record (native-inputs.jsonl) for the ticks per second. A phase's figures leave out its first SETTLE
ticks (the placement and what it loads) and the ticks of a census.

The census names a class by its vtable's address in the running X4.exe; --exe (that build's X4.exe, read only) gives
the names from the executable's own type information. --save (the session's save) names the sectors.
Attention levels (X4 9.00): 3 in the cluster, 5 in the sector, 6 a zone of the sector out of sight, 7 visible (the
level from which an object has its bodies and the full flight and weapon code), 8 the player's zone, 9 nearby,
10 in the room. Everything below 7 is the cheap simulation."""
import argparse
import gzip
import json
import re
import statistics
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]

SETTLE = 450
# The phases of action_tests.py perffar: name -> (first tick, last tick, what it is)
PHASES3 = (('A', 300, 1800, 'all three together at the start'),
           ('B', 1800, 3300, 'player 2 at a trade station, 1 and 3 at the start'),
           ('C', 3300, 4800, 'player 3 in a third sector as well: three places'),
           ('D', 4800, 6300, 'player 1 in a quiet sector: nobody at the start any more'),
           ('E', 6300, 8400, "a battle of 31 ships around player 3: battle, trade and quiet, far apart"),
           ('F', 8400, 10500, 'all three together in the battle'))
PHASES2 = (('A', 300, 1800, 'both together at the start'),
           ('B', 1800, 3300, 'player 2 at a trade station, player 1 at the start'),
           ('D', 4800, 6300, 'player 1 in a quiet sector: nobody at the start any more'),
           ('E', 6300, 8400, 'a battle of 31 ships around player 1: battle and trade, far apart'),
           ('F', 8400, 10500, 'both together in the battle'))
LOCAL = ('U::UIElement', 'U::EffectObject')   # made by each client for its own picture
KL = re.compile(r' class="([^"]+)"')
MA = re.compile(r' macro="([^"]+)"')
ID = re.compile(r' id="\[0x([0-9a-f]+)\]"')
CODE = re.compile(r' code="([^"]+)"')
FIELD = re.compile(r'(\w+)=(\S+)')


# ---------------------------------------------------------------------------------------------------------------------
# The session save: sectors and stations

def scan_save(path):
    """{sector macro: {'id', 'ships', 'zones', 'components', 'stations': [{'id', 'code', 'components'}]}} of a save."""
    stack, sectors, cur, station = [], {}, None, None
    with gzip.open(path, 'rt', encoding='utf-8', errors='replace') as f:
        for line in f:
            s = line.lstrip()
            if s.startswith('<component '):
                rest = s.rstrip()
                k, m, i, c = KL.search(rest), MA.search(rest), ID.search(rest), CODE.search(rest)
                klass = k.group(1) if k else ''
                node = {'class': klass, 'id': i.group(1).rjust(16, '0') if i else None, 'code': c.group(1) if c else None, 'components': 0}
                if klass == 'sector':
                    cur = sectors[m.group(1) if m else '?'] = {'id': node['id'], 'ships': 0, 'zones': 0, 'components': 0, 'stations': []}
                elif cur is not None:
                    cur['components'] += 1
                    if station is not None:
                        station['components'] += 1
                    if klass == 'station':
                        station = node
                        cur['stations'].append(node)
                    elif klass.startswith('ship_'):
                        cur['ships'] += 1
                    elif klass == 'zone':
                        cur['zones'] += 1
                if not rest.endswith('/>'):
                    stack.append(node)
            elif s.startswith('</component>') and stack:
                node = stack.pop()
                if node is station:
                    station = None
                if node['class'] == 'sector':
                    cur = None
    for d in sectors.values():
        d['stations'] = [{'id': x['id'], 'code': x['code'], 'components': x['components']} for x in d['stations']]
    return sectors


def pick_places(sectors, home=None):
    """The scenario's places from a scan: the trade station (the largest station of the sector with the most ships times
    stations, the start sector left out), the quiet sector and the battle sector (stock sectors named below when the save
    has them, else the two with the fewest ships that have a station)."""
    busy = max((m for m in sectors if m != home and sectors[m]['stations']), key=lambda m: sectors[m]['ships'] * len(sectors[m]['stations']))
    station = max(sectors[busy]['stations'], key=lambda x: x['components'])
    calm = sorted((m for m in sectors if m not in (home, busy) and sectors[m]['stations'] and sectors[m]['ships']), key=lambda m: sectors[m]['ships'])
    quiet = 'cluster_31_sector001_macro' if 'cluster_31_sector001_macro' in sectors else calm[0]
    battle = 'cluster_42_sector002_macro' if 'cluster_42_sector002_macro' in sectors else calm[1]
    return {'trade_sector': busy, 'trade_station': station['id'], 'trade_code': station['code'], 'quiet_sector': quiet, 'battle_sector': battle}


# ---------------------------------------------------------------------------------------------------------------------
# Class names from X4.exe's type information (read only)

class Exe:
    """vtable RVA -> class name through the vtable's RTTI locator (MSVC x64: [vtable-8] -> locator, its +12 the type
    descriptor's RVA, the decorated name from +16)."""

    def __init__(self, path):
        self.data = Path(path).read_bytes()
        pe = struct.unpack_from('<I', self.data, 0x3c)[0]
        count = struct.unpack_from('<H', self.data, pe + 6)[0]
        optional = struct.unpack_from('<H', self.data, pe + 20)[0]
        self.base = struct.unpack_from('<Q', self.data, pe + 24 + 24)[0]
        self.sections = []
        at = pe + 24 + optional
        for i in range(count):
            vsize, va, rsize, raw = struct.unpack_from('<IIII', self.data, at + i * 40 + 8)
            self.sections.append((va, max(vsize, rsize), raw, rsize))

    def offset(self, rva):
        for va, size, raw, rsize in self.sections:
            if va <= rva < va + size and rva - va < rsize:
                return raw + rva - va
        return None

    def name(self, vtable_rva):
        at = self.offset(vtable_rva - 8)
        if at is None:
            return None
        locator = struct.unpack_from('<Q', self.data, at)[0] - self.base
        at = self.offset(locator) if 0 < locator < 1 << 32 else None
        if at is None or struct.unpack_from('<I', self.data, at)[0] != 1:
            return None
        at = self.offset(struct.unpack_from('<I', self.data, at + 12)[0])
        if at is None:
            return None
        raw = self.data[at + 16:at + 16 + 200].split(b'\0', 1)[0].decode('ascii', 'replace')
        m = re.match(r'\.\?A[VU](.+?)@@$', raw)
        if not m:
            return raw
        return '::'.join(reversed(m.group(1).split('@')))


# ---------------------------------------------------------------------------------------------------------------------
# A client's log

def read_log(path):
    """{'timing': {tick: (sim, pre, wait, frame)}, 'marks': {tick: {label: step}}, 'steps': {tick: samples in a step},
    'inner': {tick: {rva: step}}, 'census': {tick: {'status', 'classes', 'sectors', 'pairs'}}, 'views': {tick: text}}"""
    out = {'timing': {}, 'marks': {}, 'steps': {}, 'samples': {}, 'inner': {}, 'census': {}, 'views': {}, 'stops': [], 'passes': {}}
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            at = line.find('NATIVE_GATE ')
            if at < 0:
                continue
            text = line[at + 12:].rstrip()
            kind, _, rest = text.partition(' ')
            if kind == 'FRAME_TIMING':
                d = dict(FIELD.findall(rest))
                try:
                    out['timing'][int(d['tick'])] = (int(d['sim_us']), int(d['pre_us']), int(d['wait_us']), int(d['frame_us']))
                except (KeyError, ValueError):
                    pass
            elif kind == 'SAMPLE_PROFILE_AT':
                d = dict(FIELD.findall(rest))
                out['steps'][int(d['tick'])] = int(d['step'])
                out['samples'][int(d['tick'])] = int(d['samples'])
            elif kind == 'SAMPLE_PROFILE_ROW_AT':
                d = dict(FIELD.findall(rest))
                tick = int(d['tick'])
                if d.get('kind') == 'mark':
                    out['marks'].setdefault(tick, {})[d['label']] = int(d['step'])
                elif d.get('kind') == 'inner':
                    out['inner'].setdefault(tick, {})[d.get('rva', '?') + ('@site' if d.get('site') == '1' else '')] = int(d['step'])
            elif kind == 'ATTENTION_CENSUS':
                d = dict(FIELD.findall(rest))
                if 'levels' in d:
                    out['census'][int(d['tick'])] = {'status': d, 'levels': [int(x) for x in d['levels'].split('/')], 'classes': {}, 'sectors': {}, 'pairs': {}}
            elif kind == 'ATTENTION_CENSUS_ROW':
                d = dict(FIELD.findall(rest))
                c = out['census'].get(int(d['tick']))
                if c is None:
                    continue
                if d['kind'] == 'class':
                    c['classes'][int(d['vt'], 16)] = [int(x) for x in d['levels'].split('/')]
                elif d['kind'] == 'sector':
                    c['sectors'][d['rt']] = (d['id'], [int(x) for x in d['levels'].split('/')])
                elif d['kind'] == 'pair':
                    c['pairs'][(d['rt'], int(d['vt'], 16))] = [0] * 5 + [int(x) for x in d['high'].split('/')]
            elif kind in ('REGION_PASS', 'MASS_TRAFFIC'):
                d = dict(FIELD.findall(rest))
                try:
                    out['passes'].setdefault(kind, {})[int(d['tick'])] = (int(d['joins']), int(d['busy']), int(d['total_wait_us']), int(d['max_wait_us']))
                except (KeyError, ValueError):
                    pass
            elif kind == 'VIEW_POINTS' and ' viewpoints=' in rest:
                m = re.match(r'tick=(\d+) ', rest)
                if m:
                    out['views'][int(m.group(1))] = rest
            elif (kind == 'STOP' and ' reason=1 ' not in rest + ' ') or kind == 'PILOT_STOP_WHY':   # reason 1: the relay ended the session
                out['stops'].append(text[:200])
    return out


def relay_times(run_dir):
    """{tick: released_at} of the relay's record."""
    out = {}
    try:
        with open(Path(run_dir) / 'native-inputs.jsonl', encoding='utf-8') as f:
            for line in f:
                m = re.match(r'\{"tick":(\d+),"released_at":([\d.]+)', line)
                if m:
                    out[int(m.group(1))] = float(m.group(2))
    except OSError:
        pass
    return out


def tps(times, first, last):
    ticks = [t for t in times if first <= t <= last]
    if len(ticks) < 2:
        return None
    a, b = min(ticks), max(ticks)
    return (b - a) / (times[b] - times[a]) if times[b] > times[a] else None


def window(log, first, last, census_every=300):
    """One client's figures over the ticks first..last."""
    ticked = [(t, v) for t, v in log['timing'].items() if first <= t <= last and t % census_every]
    rows = [v for _, v in ticked]
    out = {'ticks': len(rows)}
    if rows:
        # the worst steps, not only the mean: a step is the simulation plus the gate's work before it (census ticks left out)
        steps = sorted(r[0] + r[1] for r in rows)
        out.update(step_p99_ms=steps[int(0.99 * (len(steps) - 1))] / 1000, step_max_ms=steps[-1] / 1000,
                   over_50=sum(1 for x in steps if x > 50000), over_100=sum(1 for x in steps if x > 100000),
                   worst=[(t, (v[0] + v[1]) / 1000) for t, v in sorted(ticked, key=lambda tv: -(tv[1][0] + tv[1][1]))[:5]])
        sim = [r[0] for r in rows]
        out.update(sim_ms=statistics.fmean(sim) / 1000, sim_median_ms=statistics.median(sim) / 1000, sim_p95_ms=sorted(sim)[int(0.95 * (len(sim) - 1))] / 1000,
                   pre_ms=statistics.fmean(r[1] for r in rows) / 1000, wait_ms=statistics.fmean(r[2] for r in rows) / 1000)
        out['step_ms'] = out['sim_ms'] + out['pre_ms']
    at = sorted(t for t in log['marks'] if first <= t <= last and t in log['steps'])
    if len(at) >= 2:
        a, b = at[0], at[-1]
        total = log['steps'][b] - log['steps'][a]
        if total > 0 and rows:
            out['samples'] = total
            out['marks_ms'] = {k: (log['marks'][b].get(k, 0) - log['marks'][a].get(k, 0)) / total * out['sim_ms'] for k in log['marks'][b]}
            inner = {k: log['inner'].get(b, {}).get(k, 0) - log['inner'].get(a, {}).get(k) for k in log['inner'].get(b, {}) if k in log['inner'].get(a, {})}
            out['inner_ms'] = dict(sorted(((k, v / total * out['sim_ms']) for k, v in inner.items()), key=lambda kv: -kv[1])[:16])
    for kind, rows in log.get('passes', {}).items():
        at = sorted(t for t in rows if first <= t <= last)
        if len(at) >= 2 and rows[at[-1]][0] > rows[at[0]][0]:
            a, b = rows[at[0]], rows[at[-1]]
            joins = b[0] - a[0]
            # max_wait_us is the longest wait since the arm: the window's own longest only when it rose in the window
            out[kind.lower()] = {'join_ms': (b[2] - a[2]) / joins / 1000, 'busy': (b[1] - a[1]) / joins, 'joins': joins,
                                 'max_ms': b[3] / 1000, 'max_rose': b[3] > a[3]}
    census = sorted(t for t in log['census'] if first <= t <= last)
    if census:
        out['census_tick'] = census[-1]
    return out


def census_table(census, sectors_by_id, exe, top=14):
    """A census as {'levels', 'high' (>= 7), 'sectors': [(name, levels)], 'classes': [(name, high, levels)]}."""
    def named(vt):
        return (exe.name(vt) if exe else None) or '%x' % vt
    sectors = []
    for rt, (key, levels) in census['sectors'].items():
        if sum(levels[6:]) or sum(levels[5:6]) > 0 and sum(levels[7:]):
            name = sectors_by_id.get(key.lstrip('0').rjust(16, '0'), key.lstrip('0') or rt)
            kinds = sorted(((named(vt), sum(lv[7:])) for (r, vt), lv in census['pairs'].items() if r == rt and sum(lv[7:])), key=lambda x: -x[1])[:top]
            sectors.append({'sector': name, 'levels': levels, 'high': sum(levels[7:]), 'kinds': kinds})
    sectors.sort(key=lambda s: -s['high'])
    classes = sorted(((named(vt), sum(lv[7:]), lv) for vt, lv in census['classes'].items() if sum(lv[7:])), key=lambda x: -x[1])[:top * 2]
    return {'levels': census['levels'], 'total': sum(census['levels']), 'high': sum(census['levels'][7:]), 'sectors': sectors,
            'classes': [{'class': n, 'high': h, 'levels': lv} for n, h, lv in classes]}


def client_logs(run_dir):
    run_dir = Path(run_dir)
    return {int(p.parent.name[6:]): p for p in sorted(run_dir.glob('client*/engine-output.log'))}


def report(run_dir, save=None, exe=None, phases=None, census_every=300):
    logs = {k: read_log(p) for k, p in client_logs(run_dir).items()}
    if not logs:
        raise SystemExit('no clientK/engine-output.log in %s' % run_dir)
    times = relay_times(run_dir)
    if phases is None:
        phases = PHASES3 if len(logs) >= 3 else PHASES2
    sectors_by_id = {}
    if save:
        sectors_by_id = {d['id']: macro.replace('_macro', '') for macro, d in scan_save(save).items() if d['id']}
    names = Exe(exe) if exe else None
    last_tick = max((max(l['timing']) for l in logs.values() if l['timing']), default=0)
    out = {'run': str(run_dir), 'clients': len(logs), 'last_tick': last_tick, 'phases': [], 'stops': {k: l['stops'][:3] for k, l in logs.items() if l['stops']}}
    for name, first, last, what in phases:
        a, b = first + SETTLE, min(last, last_tick) - 30
        if b <= a:
            continue
        row = {'phase': name, 'what': what, 'first': a, 'last': b, 'tps': tps(times, a, b), 'clients': {}}
        for k, log in sorted(logs.items()):
            w = window(log, a, b, census_every)
            if 'census_tick' in w:
                w['census'] = census_table(log['census'][w['census_tick']], sectors_by_id, names)
            row['clients'][k] = w
        out['phases'].append(row)
    # The census must be the same on every client at every tick all have: a difference is a split of the simulation.
    # Left out: the classes a client makes for its own picture (LOCAL: the cockpit's and the HUD's elements, the effects
    # it draws), which the simulation does not read; they are named, so the comparison needs --exe.
    differ, local = [], {}
    ks = sorted(logs)
    common = sorted(set.intersection(*(set(logs[k]['census']) for k in ks))) if ks else []
    for t in common:
        first = logs[ks[0]]['census'][t]
        for k in ks[1:]:
            c = logs[k]['census'][t]
            for vt in set(first['classes']) | set(c['classes']):
                if first['classes'].get(vt) == c['classes'].get(vt):
                    continue
                name = (names.name(vt) if names else None) or '%x' % vt
                if name in LOCAL:
                    local[name] = local.get(name, 0) + 1
                else:
                    differ.append((t, k, name))
    out['census_ticks'] = len(common)
    out['census_differ'] = differ[:20]
    out['census_local'] = local
    out['census_named'] = bool(names)
    return out


def fmt(v, form='%.1f'):
    return '-' if v is None else form % v


def print_report(r, detail=True):
    print('run %s: %d clients, last tick %d' % (r['run'], r['clients'], r['last_tick']))
    for k, stops in r.get('stops', {}).items():
        print('  client %s stop rows: %s' % (k, ' | '.join(stops)))
    local = ', '.join('%s at %d counts' % (n.split('::')[-1], c) for n, c in sorted(r.get('census_local', {}).items()))
    print('  census: %d counts on every client, %s%s' % (
        r['census_ticks'], 'every class of the simulation equal on every client' if not r['census_differ'] else
        'DIFFERENT (tick, client, class): %s%s' % (r['census_differ'], '' if r.get('census_named') else " (no --exe: the classes of each client are not left out)"),
        "; made by each client for itself: %s" % local if local else ''))
    print()
    print('%-5s %-11s %6s %6s | %s' % ('phase', 'ticks', 'tps', 'x real', 'per client: step ms (sim + gate before it), p95 sim, wait for the relay'))
    for p in r['phases']:
        cells = ['c%s %s (%s+%s) p95 %s wait %s' % (k, fmt(w.get('step_ms')), fmt(w.get('sim_ms')), fmt(w.get('pre_ms')), fmt(w.get('sim_p95_ms')), fmt(w.get('wait_ms')))
                 for k, w in sorted(p['clients'].items(), key=lambda kv: int(kv[0]))]
        print('%-5s %5d-%-5d %6s %6s | %s' % (p['phase'], p['first'], p['last'], fmt(p['tps']), fmt(p['tps'] / 30 if p['tps'] else None, '%.2f'), '; '.join(cells)))
        print('      %s' % p['what'])
    print()
    print('The worst steps (ms, census ticks left out): p99, max, steps over 50 ms / over 100 ms, the five worst as tick:ms')
    for p in r['phases']:
        for k, w in sorted(p['clients'].items(), key=lambda kv: int(kv[0])):
            if 'step_p99_ms' in w:
                print('%-5s c%s p99 %s max %s over50 %d over100 %d | %s' % (p['phase'], k, fmt(w['step_p99_ms']), fmt(w['step_max_ms']), w['over_50'], w['over_100'],
                                                                         ' '.join('%d:%.0f' % (t, ms) for t, ms in w['worst'])))
    print()
    print("The gate tick waits for X4's two background passes of the frame before (client 1): ms per tick, share of ticks the pass still ran")
    for p in r['phases']:
        w = p['clients'][sorted(p['clients'], key=int)[0]]
        cells = ['%s %s ms, busy %s, longest %s%s ms' % (k, fmt(w[k]['join_ms'], '%.2f'), fmt(w[k]['busy'] * 100, '%.0f%%'), '' if w[k].get('max_rose') else '<= ',
                                                        fmt(w[k].get('max_ms'), '%.1f')) for k in ('region_pass', 'mass_traffic') if k in w]
        print('%-5s %s' % (p['phase'], '; '.join(cells) or '-'))
    if not detail:
        return
    marks = ['gameclient_move', 'universe_update', 'physics_step', 'ai_director', 'md_scheduler', 'zone_move', 'ship_move', 'object_move', 'positional_move',
             'set_attention', 'weapon_fire', 'spawn_effect', 'region_move', 'agent_pathing', 'body_pass', 'ui_move', 'render_cameras', 'job_engine', 'gravidar_publish']
    print()
    print('The step by engine function, ms per step (client 1; inclusive: a function counts with everything it calls)')
    print('%-18s' % 'function' + ''.join('%8s' % p['phase'] for p in r['phases']))
    first = lambda p: p['clients'][sorted(p['clients'], key=int)[0]]
    for m in marks:
        vals = [first(p).get('marks_ms', {}).get(m) for p in r['phases']]
        if any(v is not None and v >= 0.05 for v in vals):
            print('%-18s' % m + ''.join('%8s' % fmt(v, '%.2f') for v in vals))
    print()
    print('The universe by attention level (client 1, the last count of each phase)')
    print('%-5s %8s %8s | %s' % ('phase', 'total', '>= 7', 'levels 0..11'))
    for p in r['phases']:
        c = first(p).get('census')
        if c:
            print('%-5s %8d %8d | %s' % (p['phase'], c['total'], c['high'], '/'.join(str(x) for x in c['levels'])))
    for p in r['phases']:
        c = first(p).get('census')
        if not c:
            continue
        print()
        print('phase %s: sectors holding objects at level 6 or more (levels 5/6/7/8/9/10/11)' % p['phase'])
        for s in c['sectors'][:12]:
            print('  %-30s high %6d | %s | %s' % (s['sector'], s['high'], '/'.join(str(x) for x in s['levels'][5:]),
                                              ', '.join('%s %d' % (n.split('::')[-1], h) for n, h in s['kinds'][:8])))
        print('  classes at level 7 or more: %s' % ', '.join('%s %d' % (x['class'].split('::')[-1], x['high']) for x in c['classes'][:16]))


def compare(before, after):
    print('%-5s | %-28s | %-28s | %s' % ('phase', 'before: tps, step ms c1', 'after: tps, step ms c1', 'change'))
    b_by = {p['phase']: p for p in before['phases']}
    for p in after['phases']:
        q = b_by.get(p['phase'])
        if not q:
            continue
        def one(x):
            c = x['clients'][sorted(x['clients'], key=int)[0]]
            return x['tps'], c.get('step_ms'), (c.get('census') or {}).get('high'), c.get('step_p99_ms'), c.get('step_max_ms')
        (t0, s0, h0, p0, m0), (t1, s1, h1, p1, m1) = one(q), one(p)
        change = '-' if not (s0 and s1) else 'step %+.1f%%, tps %+.1f%%, high %s -> %s, p99 %s -> %s, max %s -> %s' % (
            (s1 - s0) / s0 * 100, (t1 - t0) / t0 * 100 if t0 and t1 else 0, h0, h1, fmt(p0), fmt(p1), fmt(m0), fmt(m1))
        print('%-5s | %6s tps %7s ms          | %6s tps %7s ms          | %s' % (p['phase'], fmt(t0), fmt(s0), fmt(t1), fmt(s1), change))


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='command', required=True)
    s = sub.add_parser('ids')
    s.add_argument('save', type=Path)
    s.add_argument('--home', help="the start sector's macro (left out of the picks)")
    s.add_argument('--json', type=Path)
    s = sub.add_parser('report')
    s.add_argument('run', type=Path)
    s.add_argument('--save', type=Path)
    s.add_argument('--exe', type=Path)
    s.add_argument('--phases', help='NAME:FIRST-LAST,... instead of the scenario\'s')
    s.add_argument('--census-every', type=int, default=300)
    s.add_argument('--json', type=Path)
    s.add_argument('--brief', action='store_true')
    s = sub.add_parser('compare')
    s.add_argument('before', type=Path)
    s.add_argument('after', type=Path)
    a = p.parse_args(argv)
    if a.command == 'ids':
        sectors = scan_save(a.save)
        picks = pick_places(sectors, a.home)
        for macro, d in sorted(sectors.items(), key=lambda kv: -kv[1]['ships'])[:20]:
            print('%-32s id=%s ships=%-4d stations=%-3d zones=%-3d components=%d' % (macro, d['id'].lstrip('0'), d['ships'], len(d['stations']), d['zones'], d['components']))
        print(json.dumps(picks))
        if a.json:
            a.json.write_text(json.dumps({'sectors': sectors, 'picks': picks}), encoding='utf-8')
        return 0
    if a.command == 'report':
        phases = None
        if a.phases:
            phases = [(n, int(x.split('-')[0]), int(x.split('-')[1]), '') for n, x in (item.split(':') for item in a.phases.split(','))]
        r = report(a.run, a.save, a.exe, phases, a.census_every)
        print_report(r, not a.brief)
        if a.json:
            a.json.write_text(json.dumps(r), encoding='utf-8')
        return 0
    compare(json.loads(a.before.read_text(encoding='utf-8')), json.loads(a.after.read_text(encoding='utf-8')))
    return 0


if __name__ == '__main__':
    sys.exit(main())
