"""The per-client plans of native_gate_ui_replay_script, read from their Lua text, and the check every plan goes through
before a session overlay is built (tools/build_play_overlay.py).

A canonical op (K.CANONICAL in tools/dev/native_gate_ui_replay_core.lua: a test fixture that changes the simulation, as
X4's docking computer on a slot's ship, dock_kit) runs on the client whose plan holds it, outside every scope. Every
client must hold it, at the same tick and with the same arguments, or the clients' worlds part. Seen 28 Nov: a two-client
plan with each slot's dock_kit in its own client's plan only gave each client the docking computer on its own slot's ship;
X4's landing check (U::Player::vfunc674 -> 7d1c70, the docking computer's reach box) landed slot 1's ship on client 1
alone, a desync at tick 2041 that read as the gate's for a day. So a canonical op in fewer than all plans, or with other
ticks or arguments, is refused before the overlay is built, by name.

  python tools/dev/native_gate_ui_replay_plans.py check "{{...},{...}}"   (exit 1 and the reasons when refused)
"""
from collections import Counter
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
CORE = ROOT / 'tools/dev/native_gate_ui_replay_core.lua'
KEY = 'native_gate_ui_replay_script'


class PlanError(ValueError):
    """A plan that is refused: the message names the op, its tick and arguments, and the clients that miss it."""


def canonical_ops(core_text=None):
    """The canonical op names, as native_gate_ui_replay_core.lua lists them (K.CANONICAL={name=true,...})."""
    text = core_text if core_text is not None else CORE.read_text(encoding='utf-8')
    found = re.search(r'^K\.CANONICAL=\{([^}]*)\}', text, re.M)
    if not found:
        raise PlanError('ui replay plans: K.CANONICAL not found in native_gate_ui_replay_core.lua')
    return frozenset(re.findall(r'(\w+)=true', found.group(1)))


def parse_lua(text):
    """A Lua value made of tables, strings, numbers, booleans and nil (what the plan builders write) as Python lists."""
    pos, n = 0, len(text)

    def skip():
        nonlocal pos
        while pos < n and text[pos] in ' \t\r\n':
            pos += 1

    def value():
        nonlocal pos
        skip()
        if pos >= n:
            raise PlanError('ui replay plans: the Lua text ends early')
        c = text[pos]
        if c == '{':
            pos += 1
            items = []
            skip()
            while pos < n and text[pos] != '}':
                items.append(value())
                skip()
                if pos < n and text[pos] in ',;':
                    pos += 1
                    skip()
            if pos >= n:
                raise PlanError('ui replay plans: a table is not closed')
            pos += 1
            return items
        if c in '\'"':
            end, out = pos + 1, []
            while end < n and text[end] != c:
                if text[end] == '\\' and end + 1 < n:
                    out.append(text[end + 1])
                    end += 2
                    continue
                out.append(text[end])
                end += 1
            if end >= n:
                raise PlanError('ui replay plans: a string is not closed')
            pos = end + 1
            return ''.join(out)
        word = re.match(r'-?(?:0[xX][0-9a-fA-F]+|\d+(?:\.\d*)?(?:[eE][-+]?\d+)?|\.\d+(?:[eE][-+]?\d+)?)|true|false|nil', text[pos:])
        if not word:
            raise PlanError('ui replay plans: no Lua value at %r' % text[pos:pos + 20])
        pos += word.end()
        w = word.group(0)
        if w in ('true', 'false'):
            return w == 'true'
        if w == 'nil':
            return None
        if re.fullmatch(r'-?0[xX][0-9a-fA-F]+', w):
            return int(w, 16)
        number = float(w)
        return int(number) if number == int(number) and '.' not in w and 'e' not in w.lower() else number

    result = value()
    skip()
    if pos != n:
        raise PlanError('ui replay plans: text after the plans: %r' % text[pos:pos + 20])
    return result


def freeze(v):
    return tuple(freeze(x) for x in v) if isinstance(v, list) else v


def canonical_entries(plan, names):
    """A client's canonical entries: (tick, op, args...), every one of them (an 'every' entry with a canonical op inside
    counts whole)."""
    out = []
    for entry in plan:
        if not isinstance(entry, list) or len(entry) < 2:
            continue
        op = entry[1]
        if op in names:
            out.append(freeze(entry))
        elif op == 'every' and len(entry) > 4 and any(isinstance(inner, list) and inner and inner[0] in names for inner in entry[4] or []):
            out.append(freeze(entry))
    return Counter(out)


def check(plans, names=None):
    """Refuse (PlanError) a canonical op that is not in every client's plan at the same tick with the same arguments."""
    names = canonical_ops() if names is None else names
    if not isinstance(plans, list) or not all(isinstance(p, list) for p in plans):
        raise PlanError('ui replay plans: one list per client expected')
    if len(plans) < 2:
        return
    per = [canonical_entries(p, names) for p in plans]
    every = set().union(*per)
    problems = []
    for entry in sorted(every, key=lambda e: (e[0] if isinstance(e[0], (int, float)) else 0, str(e))):
        counts = [c[entry] for c in per]
        if len(set(counts)) > 1:
            missing = [k + 1 for k, c in enumerate(counts) if c < max(counts)]
            problems.append("canonical op '%s' at tick %s with %s is in client %s's plan but not in client %s's (a canonical op is "
                            "a fixture of every client's plan: the same tick, the same arguments)"
                            % (entry[1], entry[0], list(entry[2:]), ','.join(str(k + 1) for k, c in enumerate(counts) if c == max(counts)),
                               ','.join(map(str, missing))))
    if problems:
        raise PlanError('ui replay plans refused: ' + '; '.join(problems))


def check_text(text, names=None):
    check(parse_lua(text), names)


def check_sets(sets, names=None):
    """The check for a build's --set items (KEY=LUA): the plans' item, when there is one."""
    for item in sets:
        key, sep, value = item.partition('=')
        if sep and key.strip() == KEY:
            check_text(value.strip(), names)


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == 'check':
        try:
            check_text(sys.argv[2])
        except PlanError as e:
            print(e)
            sys.exit(1)
        print('ok')
        sys.exit(0)
    print(__doc__)
    sys.exit(2)
