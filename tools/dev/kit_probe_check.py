"""A kit's Lua against the source its gate DLL was built from (rejoin-6, 14 Dec).

A test kit assembled by hand (a release kit plus a newer gate DLL and some newer repo files) ran for a day with a Lua
probe older than its DLL: the session-config keys of the newer switches (native_gate_join_sjob and five more) reached
no Lua block, so every run that set them through the config ran on the DLL's defaults instead. This check refuses
such a kit: every key the DLL's source names in its defaults list (tools/dev/native_gate_defaults.lua, the
{'native_gate_...', 'description'} rows) must be read by some Lua file of the kit (its repo/tools/dev/*.lua other
than the defaults list itself). It names the keys that no Lua file reads.

    python tools/dev/kit_probe_check.py --source <the DLL's source tree> --kit <kit folder (holding repo/)>

Exit 0: the kit reads every key; 1: the missing keys are printed; 2: a file is missing.
"""
import argparse
from pathlib import Path
import re
import sys

DEFAULTS = 'tools/dev/native_gate_defaults.lua'
KEY_ROW = re.compile(r"\{'(native_gate_[a-z0-9_]+)'")
# Keys the defaults list documents that no Lua file reads by name (read by the launcher or the gate's own config walk).
KNOWN_UNREAD = frozenset({'native_gate_world_timing_fields'})


def defaults_keys(text):
    """The keys of a defaults list's rows, sorted and unique."""
    return sorted(set(KEY_ROW.findall(text)))


def unread_keys(keys, lua_texts):
    """The keys that none of the Lua texts names (as cfg.<key>, cfg['<key>'] or any other mention of the whole key)."""
    missing = []
    for key in keys:
        if key in KNOWN_UNREAD:
            continue
        word = re.compile(r'(?<![A-Za-z0-9_])' + re.escape(key) + r'(?![A-Za-z0-9_])')
        if not any(word.search(text) for text in lua_texts):
            missing.append(key)
    return missing


def kit_lua_texts(kit):
    """The kit's Lua files that read the session config (repo/tools/dev/*.lua, the defaults list left out)."""
    folder = Path(kit) / 'repo' / 'tools' / 'dev'
    files = sorted(p for p in folder.glob('*.lua') if p.name != Path(DEFAULTS).name)
    return [p.read_text(encoding='utf-8', errors='replace') for p in files]


def check(source, kit):
    """The missing keys (empty when the kit reads every one); FileNotFoundError when a side has no files."""
    keys = defaults_keys((Path(source) / DEFAULTS).read_text(encoding='utf-8'))
    texts = kit_lua_texts(kit)
    if not keys or not texts:
        raise FileNotFoundError(f'no defaults keys in {source} or no Lua files in {kit}')
    return unread_keys(keys, texts)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    p.add_argument('--source', required=True, help="the gate DLL's source tree (its tools/dev/native_gate_defaults.lua)")
    p.add_argument('--kit', required=True, help='the kit folder (repo/tools/dev/*.lua)')
    args = p.parse_args(argv)
    try:
        missing = check(args.source, args.kit)
    except (OSError, FileNotFoundError) as error:
        print(f'KIT_PROBE_CHECK refused: {error}')
        return 2
    if missing:
        print(f'KIT_PROBE_CHECK refused: the kit Lua is older than its DLL; no Lua block reads {len(missing)} key(s): '
              + ', '.join(missing))
        return 1
    print('KIT_PROBE_CHECK ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
