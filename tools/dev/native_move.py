"""Move the native engine's files into the purpose tree, as renames, and rewrite every path that names them.

    python tools/dev/native_move.py --map TREE-MAP.tsv [--dry-run]

The map has one row per file under src/native/engine: old path TAB new path [TAB note], repo-relative. The script
renames the files (git sees renames: the content changes only where a path is named), rewrites the #include lines to
paths from src/native/engine (every build passes -I src/native/engine), rewrites the file names in comments of the C,
Lua and XML files and everywhere in the other text files of the repository, and applies the hand fixes listed in
FIXES (tools that list the folder flat). It stops before touching anything when the map does not cover the tree or a
fix no longer matches. Run it on a clean checkout; review with git status and git diff -M.
"""
import argparse
import os
import posixpath
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENGINE = 'src/native/engine'
LIBRARY = 'src/native/x4'   # the X4 library beside the engine moves into engine/x4/
SKIP_TREES = ('third_party/',)
TEXT_SUFFIXES = {'.py', '.md', '.txt', '.json', '.tsv', '.yml', '.yaml', '.lua', '.xml', '.c', '.h', '.S', '.ps1',
                 '.sh', '.cmd', '.bat', '.toml', '.cfg', '.ini', '.rs', '.html', '.csv', ''}
INCLUDE = re.compile(r'^(\s*#\s*include\s*")([^"]+)(".*)$')

# Hand fixes after the generic rewrite: (file, old text, new text). Each old text must occur exactly once.
# The builds find the moved headers through -I src/native/engine; tools that listed the flat folder read the tree
# (tools/dev/native_tree.py) and name a file by its path from src/native/engine.
FIXES = [
    ('tools/dev/build_native_gate.py',
     "    source = ROOT/'src/native/engine'\n",
     "    source = ROOT/'src/native/engine'\n"
     "    common += ['-I', str(source)]   # the modules name each other by their paths from here\n"),
    ('tools/dev/arm_dryrun.py',
     "import sys\nfrom pathlib import Path\n",
     "import sys\nfrom pathlib import Path\n\nimport native_tree as T\n"),
    ('tools/dev/arm_dryrun.py',
     "    files = [ENGINE / 'core/gate.c'] + sorted(p for p in ENGINE.glob('lockstep_*.h') if p.name not in SKIP_FILES)\n",
     "    files = [ENGINE / 'core/gate.c'] + [p for p in T.module_headers() if T.relative(p) not in SKIP_FILES]\n"),
    ('tools/dev/arm_dryrun.py',
     "                        f'{f.name}:{text.count(chr(10), 0, m.start()) + 1}'))",
     "                        f'{T.relative(f)}:{text.count(chr(10), 0, m.start()) + 1}'))"),
    ('tools/dev/arm_dryrun.py',
     "    for f in sorted(p for p in ENGINE.glob('lockstep_*.h') if p.name not in SKIP_FILES):\n",
     "    for f in [p for p in T.module_headers() if T.relative(p) not in SKIP_FILES]:\n"),
    ('tools/dev/arm_dryrun.py',
     "        out += [(m.group(1), f'{f.name}:{text.count(chr(10), 0, m.start()) + 1}') for m in UNWIND.finditer(text)]",
     "        out += [(m.group(1), f'{T.relative(f)}:{text.count(chr(10), 0, m.start()) + 1}')\n"
     "                for m in UNWIND.finditer(text)]"),
    ('tools/dev/arm_dryrun.py',
     "           '-fno-sanitize=undefined', '-w',\n",
     "           '-fno-sanitize=undefined', '-w', '-I', str(ENGINE),\n"),
    ('tools/dev/lockstep_linux_map.py',
     "import json\nimport re\n",
     "import json\nimport os\nimport re\n"),
    ('tools/dev/lockstep_linux_map.py',
     "from pathlib import Path\n\nROOT",
     "from pathlib import Path\n\nimport native_tree\n\nROOT"),
    ('tools/dev/lockstep_linux_map.py',
     ("def gate_files(source):\n"
      "    source = Path(source)\n"
      "    return sorted(source.glob('lockstep_*.h')) + sorted(source.glob('core/gate.c'))\n",
      "def gate_files(source):\n"
      "    \"\"\"The gate's sources: the engine's modules and the gate, then the X4 library (src/native/x4, the engine's\n"
      "    sibling) when the engine has one.\"\"\"\n"
      "    source = Path(source)\n"
      "    library = source.parent / 'x4'\n"
      "    x4 = sorted(library.rglob('*.h')) if (library / 'x4.h').exists() else []\n"
      "    return sorted(source.glob('lockstep_*.h')) + sorted(source.glob('core/gate.c')) + x4\n"),
     "def gate_files(source):\n"
     "    \"\"\"The gate's sources: its module headers (the X4 library in x4/ among them) and the gate.\"\"\"\n"
     "    return native_tree.gate_sources(Path(source))\n"),
    ('tools/dev/lockstep_linux_map.py',
     "    texts = {Path(f).name: strip_comments(Path(f).read_text(encoding='utf-8', errors='replace'))\n"
     "             for f in files}\n",
     "    files = [Path(f) for f in files]\n"
     "    top = Path(os.path.commonpath([f.parent for f in files])) if files else Path('.')   # a file by its path from here\n"
     "    texts = {f.relative_to(top).as_posix(): strip_comments(f.read_text(encoding='utf-8', errors='replace'))\n"
     "             for f in files}\n"),
    ('tools/dev/lockstep_linux_map.py',
     "thunk|wire$|^state$|^params$|",
     "thunk|wire$|^shield_state$|^params_trace$|"),
    ('tools/dev/x4_build_table.py',
     "import lockstep_linux_map as L  # noqa: E402\n",
     "import lockstep_linux_map as L  # noqa: E402\nimport native_tree as T  # noqa: E402\n"),
    ('tools/dev/x4_build_table.py',
     tuple("    files = sorted(ENGINE.glob('lockstep_*.h')) + [ENGINE / 'core/gate.c']" + library + "\n"
           "    tests = sorted(ENGINE.glob('test_lockstep_*.h')) + sorted(ENGINE.glob('test_lockstep_*.c')) + \\\n"
           "        sorted(ENGINE.glob('test_portable_*.c'))\n"
           "    return [f for f in files if f.name != HEADER.name], tests\n"
           for library in ('', " + sorted((ROOT / 'src/native/x4').rglob('*.h'))")),
     "    files = T.gate_sources()\n"
     "    tests = [f for f in T.test_sources(suffixes=('.h', '.c')) if f.name not in TEST_HELPERS]\n"
     "    return [f for f in files if f != HEADER], tests\n"),
    ('tools/dev/x4_build_table.py',
     "SUMMARY = ROOT / 'src/lockstep/launcher/x4_builds.py'\n",
     "SUMMARY = ROOT / 'src/lockstep/launcher/x4_builds.py'\n"
     "# test files that are no module's test: shared helpers and the rotation library's XML fixtures\n"
     "TEST_HELPERS = {'test_fp_attack_scenario.h', 'test_fp_redirect_vectors.h', 'test_wide_snprintf.h',\n"
     "                'test_rotation_xml_input.c', 'test_rotation_xml_scope.c'}\n"),
    ('tools/dev/x4_build_table.py',
     "                where = f'{f.name}:{i + 1}'\n",
     "                where = f'{T.relative(f)}:{i + 1}'\n"),
    ('tools/dev/x4_build_table.py',
     "                out.append((hit, lit, f'{f.name}:{i + 1}', True))\n",
     "                out.append((hit, lit, f'{T.relative(f)}:{i + 1}', True))\n"),
    ('tools/dev/x4_build_table.py',
     "                out.extend((a, lit, f'{f.name}:{i + 1}', False) for a in places)\n",
     "                out.extend((a, lit, f'{T.relative(f)}:{i + 1}', False) for a in places)\n"),
    ('tools/dev/x4_map_audit.py',
     "import lockstep_linux_map as L  # noqa: E402\n",
     "import lockstep_linux_map as L  # noqa: E402\nimport native_tree as T  # noqa: E402\n"),
    ('tools/dev/x4_map_audit.py',
     "    files = sorted(ENGINE.glob('lockstep_*.h')) + [ENGINE / 'core/gate.c']\n"
     "    return {f.name: f.read_text(encoding='utf-8', errors='replace') for f in files if f.name not in SKIP}\n",
     "    return {T.relative(f): f.read_text(encoding='utf-8', errors='replace') for f in T.gate_sources()\n"
     "            if T.relative(f) not in SKIP}\n"),
    ('tools/dev/x4_rva_rewrite.py',
     "import sys\nfrom pathlib import Path\n",
     "import sys\nfrom pathlib import Path\n\nsys.path.insert(0, str(Path(__file__).resolve().parent))\n"
     "import native_tree as T  # noqa: E402\n"),
    ('tools/dev/x4_rva_rewrite.py',
     "    files = files or [f for f in sorted(E.glob('lockstep_*.h')) + [E / 'core/gate.c'] if f.name not in SKIP]\n",
     "    files = files or [f for f in T.gate_sources() if T.relative(f) not in SKIP]\n"),
    ('tools/dev/x4_rva_rewrite.py',
     "        new, n = rewrite_forward(t, f.name)\n"
     "        new, m = rewrite_reverse(new, f.name, review)\n",
     "        new, n = rewrite_forward(t, T.relative(f))\n"
     "        new, m = rewrite_reverse(new, T.relative(f), review)\n"),
    ('tools/dev/x4_rva_rewrite.py',
     "            out(f'{f.name}: {n} forward, {m} back')\n",
     "            out(f'{T.relative(f)}: {n} forward, {m} back')\n"),
    ('tools/dev/fp_inventory.py',
     "re.findall(r'src/native/engine/(lockstep_\\w+\\.[ch])'",
     "re.findall(r'src/native/engine/((?!linux/)[\\w/]+\\.[ch])'"),
    ('tools/dev/linux_people/cov_exclude.py',
     "files = set(glob.glob('src/native/engine/lockstep_world_*.h'))",
     "files = set(glob.glob('src/native/engine/**/world_*.h', recursive=True))"),
    ('tools/dev/linux_people/cov_exclude.py',
     "    for f in glob.glob('src/native/engine/lockstep_*.h') + ['src/native/engine/core/gate.c']:\n"
     "        if os.path.basename(f).startswith('test_'):\n",
     "    for f in glob.glob('src/native/engine/**/*.h', recursive=True) + ['src/native/engine/core/gate.c']:\n"
     "        if os.path.basename(f).startswith('test_') or f.replace(os.sep, '/').startswith('src/native/engine/linux/'):\n"),
    ('tools/dev/linux_people/coverage.py',
     "    src = open('src/native/engine/lockstep_%s.h' % mod).read()\n",
     "    src = open(glob.glob('src/native/engine/**/%s.h' % mod, recursive=True)[0]).read()\n"),
    ('tools/dev/linux_people/coverage.py',
     "import re, json, pickle, os, bisect, sys\n",
     "import re, json, pickle, os, bisect, sys, glob\n"),
    ('tests/test_native_gate_status_rows.py',
     "    return {path.name: path.read_text(encoding='utf-8') for path in sorted(ENGINE.glob('*'))\n"
     "            if path.suffix in ('.h', '.c') and not path.name.startswith('test_')}\n",
     "    return {path.relative_to(ENGINE).as_posix(): path.read_text(encoding='utf-8') for path in sorted(ENGINE.rglob('*'))\n"
     "            if path.suffix in ('.h', '.c') and path.relative_to(ENGINE).parts[0] != 'linux'\n"
     "            and 'tests' not in path.relative_to(ENGINE).parts}\n"),
    ('tests/test_native_gate_thunk_page.py',
     "ROOT = Path(__file__).resolve().parents[1]/'src/native/engine'\n",
     "ROOT = Path(__file__).resolve().parents[1]/'src/native/engine'\n"
     "SOURCES = [p for p in sorted(ROOT.rglob('*')) if p.suffix in ('.h', '.c')\n"
     "           and p.relative_to(ROOT).parts[0] != 'linux' and 'tests' not in p.relative_to(ROOT).parts]\n"
     "MODULES = {p.stem: p for p in SOURCES}\n"
     "MODULES['params'] = MODULES['params_trace']   # the PARAMS diagnostic, diagnostics/traces/params_trace.h\n"),
    ('tests/test_native_gate_thunk_page.py',
     "        for stem, offset in INSTALLERS.items():\n"
     "            text = (ROOT/f'lockstep_{stem}.h').read_text()\n",
     "        for stem, offset in INSTALLERS.items():\n"
     "            text = MODULES[stem].read_text()\n"),
    ('tests/test_native_gate_thunk_page.py',
     "        for path in ROOT.glob('lockstep*'):\n"
     "            if path.suffix not in ('.h','.c'):\n"
     "                continue\n",
     "        for path in SOURCES:\n"),
    ('tests/test_native_gate_thunk_page.py',
     "        for stem, offset in (('params', 320), ('attention', 576), ('damage', 736), ('solver', 2304)):\n"
     "            text = (ROOT/f'lockstep_{stem}.h').read_text()\n",
     "        for stem, offset in (('params', 320), ('attention', 576), ('damage', 736), ('solver', 2304)):\n"
     "            text = MODULES[stem].read_text()\n"),
    ('tests/test_lockstep_linux_map.py',
     "def gate_dir(tmp):\n",
     "def gate_dir(tmp):\n    (tmp / 'core').mkdir()\n    (tmp / 'session').mkdir()\n"),
    ('tests/test_nat_traversal.py',
     "FLAGS = ['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-ffp-contract=off']\n",
     "FLAGS = ['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-ffp-contract=off', '-I', str(ENGINE)]\n"),
    ('tests/test_nat_traversal.py',
     "                subprocess.run([zig, 'cc', '-target', 'x86_64-linux-gnu.2.17', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror',\n"
     "                                str(ENGINE/source),",
     "                subprocess.run([zig, 'cc', '-target', 'x86_64-linux-gnu.2.17', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror',\n"
     "                                '-I', str(ENGINE), str(ENGINE/source),"),
    ('tools/dev/check_portable_rotation_c.py',
     "        common=['-std=c11','-Wall','-Wextra','-Werror']+([] if os.name=='nt' else ['-fPIC'])\n",
     "        common=['-std=c11','-Wall','-Wextra','-Werror','-I',str(SOURCE)]+([] if os.name=='nt' else ['-fPIC'])\n"),
    ('tools/dev/native_scan_check.py',
     "import lockstep_linux_map as L  # noqa: E402\n",
     "import lockstep_linux_map as L  # noqa: E402\nimport native_tree as N  # noqa: E402\n"),
    ('tools/dev/native_scan_check.py',
     "    others = [p for p in sorted(engine.rglob('lockstep_*.h')) if p.name not in names and p.name != 'x4/build_table.h']\n",
     "    others = [p for p in N.module_headers(engine) if p.name not in names and N.relative(p, engine) != 'x4/build_table.h']\n"),
    ('tools/dev/native_scan_check.py',   # --tree reads a tree from before the move too
     "f.name != 'x4/build_table.h'", "f.name not in ('lockstep_build_table.h', 'build_table.h')", 'every'),
    ('third_party/monocypher-4.0.2/PIN.txt',   # our pin note, not a vendor file
     "(src/native/engine/lockstep_wire_crypto.h)",
     "(src/native/engine/core/net/wire_crypto.h)"),
    ('docs/NETPLAY.md', "`src/native/engine/lockstep_nat*.h`", "`src/native/engine/core/net/nat*.h`"),
    ('docs/PLAYERS.md', "`src/native/engine/lockstep_ui_replay*.h`", "`src/native/engine/presentation/ui/replay/ui_replay*.h`"),
    ('tools/dev/check_rotation_xml.py',
     '        command = [args.compiler, *args.compiler_arg, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2"]\n',
     '        command = [args.compiler, *args.compiler_arg, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",\n'
     '                   "-I", str(root / "src/native/engine")]\n'),
]


def git(*args, text=True):
    return subprocess.run(['git', '-C', str(ROOT), *args], check=True, capture_output=True, text=text).stdout


def engine_relative(path):
    """A repo path as the map keys it: from src/native/engine ('../x4/x4.h' for the library beside the engine)."""
    return posixpath.relpath(path, ENGINE)


def in_scope(path):
    """A tracked file the map must place: everything under the engine and under the library beside it."""
    return path.startswith((ENGINE + '/', LIBRARY + '/'))


def load_map(path):
    rows = {}
    for number, line in enumerate(Path(path).read_text(encoding='utf-8').splitlines(), 1):
        if not line.strip() or line.startswith('#'):
            continue
        cols = line.split('\t')
        if len(cols) < 2 or not in_scope(cols[0]) or not cols[1].startswith(ENGINE + '/'):
            raise SystemExit(f'{path}:{number}: not a row: {line!r}')
        rows[engine_relative(cols[0])] = engine_relative(cols[1])
    return rows


# Comments and string literals, first match wins; a token whose group 'comment' matched is a comment.
TOKENS = {
    'c': re.compile(r'(?P<comment>//[^\n]*|/\*.*?\*/)|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S),
    'lua': re.compile(r'(?P<comment>--\[(?P<eq>=*)\[.*?\](?P=eq)\]|--[^\n]*)|\[(?P<eq2>=*)\[.*?\](?P=eq2)\]|'
                      r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S),
    'xml': re.compile(r'(?P<comment><!--.*?-->)', re.S),
}


def split_regions(text, kind):
    """(is_comment, piece) for the text; kind 'c', 'lua' or 'xml'. Strings are never comments."""
    out = []
    start = 0
    for m in TOKENS[kind].finditer(text):
        if m.group('comment') is None:
            continue
        out.append((False, text[start:m.start()]))
        out.append((True, m.group(0)))
        start = m.end()
    out.append((False, text[start:]))
    return out


class Renamer:
    def __init__(self, moves):
        self.moves = moves   # old engine-relative path -> new engine-relative path (moved files only)
        self.new_paths = set(moves.values())
        by_name = {}
        # the library's files are named by their folder (src/native/x4/), never by a bare name like core.h
        for old, new in ((old, new) for old, new in moves.items() if not old.startswith('../')):
            by_name.setdefault(posixpath.basename(old), []).append((old, new))
        self.by_name = {name: pairs[0][1] for name, pairs in by_name.items() if len(pairs) == 1}
        self.old_by_name = {name: pairs[0][0] for name, pairs in by_name.items() if len(pairs) == 1}
        clashes = [name for name, pairs in by_name.items() if len(pairs) > 1]
        if clashes:
            raise SystemExit(f'old file names that are not unique: {clashes}')
        # a name as written in a regular expression too ('lockstep_x\.h')
        names = sorted(self.by_name, key=len, reverse=True)
        written = [re.escape(name) for name in names] + [re.escape(name.replace('.', '\\.')) for name in names]
        self.pattern = re.compile(r'(?<![\w.-])((?:[\w.-]+/)*)(' + '|'.join(written) + r')(?!\w)')
        self.left = []

    def mention(self, m):
        prefix, name = m.group(1), m.group(2)
        if '\\.' in name:
            new = self.by_name[name.replace('\\.', '.')].replace('.', '\\.')
            return prefix + new if not prefix or prefix.endswith('engine/') else m.group(0)
        new = self.by_name[name]
        if (prefix + name).split('engine/')[-1] in self.new_paths:   # already the new path
            return m.group(0)
        old = self.old_by_name[name]
        if '/' in old and (prefix + name == old or (prefix + name).endswith('/' + old)):   # a path in the folder tree
            return (prefix + name)[:-len(old)] + new
        if not prefix:
            return new
        if prefix.endswith('engine/'):
            return prefix + new
        if prefix.endswith('../'):   # a relative path from linux/ (or another engine folder) to the old flat folder
            return prefix + new
        last = prefix.rstrip('/').rsplit('/', 1)[-1]
        if last in self.by_name:   # 'a.h/b.h': two names
            return self.everywhere(prefix.rstrip('/')) + '/' + new
        self.left.append(m.group(0))
        return m.group(0)

    def everywhere(self, text):
        return self.pattern.sub(self.mention, text).replace(LIBRARY + '/', ENGINE + '/x4/')

    def in_comments(self, text, kind):
        return ''.join(self.everywhere(piece) if comment else piece for comment, piece in split_regions(text, kind))

    def strings_named(self, text, kind):
        return [m.group(0) for comment, piece in split_regions(text, kind) if not comment
                for m in self.pattern.finditer(piece) if m.group(0).split('engine/')[-1] not in self.new_paths]


def include_target(includer, written, tree):
    """(engine-relative old path, found beside the includer) for an #include in includer (repo-relative), or None."""
    beside = posixpath.normpath(posixpath.join(posixpath.dirname(includer), written))
    if in_scope(beside) and engine_relative(beside) in tree:
        return engine_relative(beside), True
    if posixpath.normpath(written) in tree:   # through -I src/native/engine
        return posixpath.normpath(written), False
    return None


def rewrite_includes(path, text, tree, moved_includer):
    in_engine_after = path.startswith(ENGINE + '/') or (in_scope(path) and engine_relative(path) in tree)
    out = []
    for line in text.split('\n'):
        m = INCLUDE.match(line)
        found = include_target(path, m.group(2), tree) if m else None
        if found is not None:
            target, beside = found
            if target != tree[target] or moved_includer:
                if in_engine_after or not beside:
                    written = tree[target]
                else:   # a file outside the engine that names it by a relative path keeps doing so
                    written = posixpath.relpath(ENGINE + '/' + tree[target], posixpath.dirname(path))
                line = m.group(1) + written + m.group(3)
        out.append(line)
    return '\n'.join(out)


def compile_time_only(line):
    """A line whose strings never reach a binary: #error/#warning text, a static assertion's message."""
    return re.match(r'\s*#\s*(error|warning)\b', line) is not None or '_Static_assert' in line


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--map', required=True, type=Path)
    parser.add_argument('--dry-run', action='store_true', help='check the map and the fixes, change nothing')
    parser.add_argument('--root', type=Path, help='the checkout to move (default: the one holding this script)')
    parser.add_argument('--batch', action='store_true',
                        help='a later batch on the folder tree: the map names every file by its path now; no hand fixes')
    args = parser.parse_args()
    if args.root:
        global ROOT
        ROOT = args.root.resolve()
    tree = load_map(args.map)
    tracked = [p for p in git('ls-files', '-z').split('\0') if p]
    in_engine = {engine_relative(p) for p in tracked if in_scope(p)}
    missing = sorted(in_engine - set(tree))
    if missing:
        raise SystemExit(f'files of the tree that the map does not place: {missing}')
    for old in sorted(set(tree) - in_engine):   # a row for a file another branch adds
        print(f'not in this tree (row kept for later): {old}')
        del tree[old]
    targets = list(tree.values())
    if len(set(targets)) != len(targets):
        raise SystemExit('two files map to one path')
    if git('status', '--porcelain', '--untracked-files=no').strip() and not args.dry_run:
        raise SystemExit('the checkout has changes: run on a clean checkout')
    moves = {old: new for old, new in tree.items() if old != new}
    renamer = Renamer(moves)

    # 1. contents, read at the old paths
    changed = {}
    strings = []
    for path in tracked:
        if path.startswith(SKIP_TREES) or path == 'tools/dev/native_move.py' or Path(path).suffix not in TEXT_SUFFIXES:
            continue
        full = ROOT / path
        if not full.is_file():
            continue
        raw = full.read_bytes()
        if b'\0' in raw:
            continue
        try:
            text = raw.decode('utf-8')
        except UnicodeDecodeError:
            continue
        suffix = Path(path).suffix
        engine_path = engine_relative(path) if in_scope(path) else None
        if suffix in ('.c', '.h', '.S'):
            new = rewrite_includes(path, text, tree, engine_path in moves)
            new = renamer.in_comments(new, 'c')
            # strings: a test program's messages and compile-time texts; the gate's own strings stay as they are
            test_program = posixpath.basename(path).startswith('test_')
            new = '\n'.join(line if INCLUDE.match(line) or not (test_program or compile_time_only(line))
                            else renamer.everywhere(line) for line in new.split('\n'))
            strings += [(path, s) for s in renamer.strings_named(new, 'c')]
        elif suffix == '.lua':
            new = renamer.in_comments(text, 'lua')
            strings += [(path, s) for s in renamer.strings_named(new, 'lua')]
        elif suffix == '.xml':
            new = renamer.in_comments(text, 'xml')
            strings += [(path, s) for s in renamer.strings_named(new, 'xml')]
        else:
            new = renamer.everywhere(text)
        if new != text:
            changed[path] = new

    # 2. hand fixes, on the rewritten text
    for path, olds, new, *every in ([] if args.batch else FIXES):
        text = changed.get(path)
        if text is None:
            text = (ROOT / path).read_bytes().decode('utf-8')
        olds = (olds,) if isinstance(olds, str) else olds   # alternatives: the text before and after another change
        if '\r\n' in text:   # a Windows checkout (core.autocrlf)
            olds = tuple(old.replace('\n', '\r\n') for old in olds)
            new = new.replace('\n', '\r\n')
        if every:   # every place, none or many
            for old in olds:
                text = text.replace(old, new)
            changed[path] = text
            continue
        found = [old for old in olds if text.count(old) == 1]
        if len(found) != 1:
            raise SystemExit(f'fix no longer matches {path}: {olds[0]!r}')
        changed[path] = text.replace(found[0], new)

    for path, name in strings:
        print(f'kept in code (not a comment): {path}: {name}')
    for left in sorted(set(renamer.left)):
        print(f'kept (another folder): {left}')
    print(f'{len(moves)} files move, {len(changed)} files rewritten')
    if args.dry_run:
        return

    # 3. write the contents at the old paths, then rename
    for path, text in changed.items():
        with open(ROOT / path, 'w', encoding='utf-8', newline='') as handle:
            handle.write(text)
    for old, new in sorted(moves.items()):
        source = ROOT / ENGINE / old
        target = ROOT / ENGINE / new
        target.parent.mkdir(parents=True, exist_ok=True)
        os.replace(source, target)
        try:
            os.removedirs(source.parent)   # a folder the move emptied (src/native/x4/generated, src/native/x4)
        except OSError:
            pass
    git('add', '-A', '--', ENGINE)   # the library's old files are deletions: git add -u below
    git('add', '-u')
    print('done: review with git status / git diff --cached -M --stat')


if __name__ == '__main__':
    main()
