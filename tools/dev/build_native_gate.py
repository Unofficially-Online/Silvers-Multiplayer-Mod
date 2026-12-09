"""Build the opt-in Windows gate experiment, separately from playable packages."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'src'))
from native.engine.build import compiler_path

# Monocypher 4.0.2 (CC0 or BSD-2-Clause, third_party/monocypher-4.0.2): the wire crypto's
# primitives (core/net/wire_crypto.h). Compiled into the gate, its tests and the relay library.
MONOCYPHER = ROOT/'third_party/monocypher-4.0.2'
MONOCYPHER_INCLUDES = ['-I', str(MONOCYPHER/'src'), '-I', str(MONOCYPHER/'src/optional')]
MONOCYPHER_SOURCES = [str(MONOCYPHER/'src/monocypher.c'), str(MONOCYPHER/'src/optional/monocypher-ed25519.c')]


# The compiles are independent of each other (each one names its own -o output), so they all start at once on a
# pool; each test run waits only for the outputs it names and runs in the script's order, as before. --jobs 1 is
# the old strictly serial build.
POOL = None
PENDING = {}
# With --test every test program runs and the failures are listed together at the end (exit code 1): FAILURES is that
# list, FAILED_OUTPUTS the outputs whose compile failed (a program among them is not run, and its stale file from an
# earlier build is removed before the compile, so no older build can answer). A plain build stops at the first error.
FAILURES = None
FAILED_OUTPUTS = set()


def fail(what, error=RuntimeError):
    if FAILURES is None:
        raise error(what)
    FAILURES.append(what)
    print(f'TEST FAILURE: {what}', flush=True)


def label(cmd):
    names = [Path(str(a)).name for a in cmd[1:] if str(a).endswith(('.exe', '.py', '.dll'))]
    return ' '.join([Path(str(cmd[0])).name]+names[:2])


def compile_(cmd, **kw):
    target = str(cmd[cmd.index('-o')+1])
    if FAILURES is not None:
        kw = dict(kw, check=False)   # looked at in compiled()
        try:
            Path(target).unlink(missing_ok=True)
        except OSError:
            pass   # held open: the compile cannot write it either, and fails
    if POOL is None:
        compiled(target, subprocess.run(cmd, **kw))
        return
    PENDING[target] = POOL.submit(subprocess.run, cmd, **kw)


def compiled(target, result):
    if FAILURES is not None and result.returncode and target not in FAILED_OUTPUTS:
        FAILED_OUTPUTS.add(target)
        fail(f'compile of {Path(target).name} exited {result.returncode}')


def wait_for(target):
    future = PENDING.get(target)
    if future is not None:
        compiled(target, future.result())


def run(cmd, **kw):
    for arg in cmd:
        wait_for(str(arg))
    if FAILURES is None:
        return subprocess.run(cmd, **kw)
    if any(str(arg) in FAILED_OUTPUTS for arg in cmd):
        fail(f'{label(cmd)} not run: its compile failed')
        return subprocess.CompletedProcess(cmd, 1, '', '')
    check = kw.pop('check', False)
    result = subprocess.run(cmd, **kw)
    if check and result.returncode:
        fail(f'{label(cmd)} exited {result.returncode}')
    return result


def checked(result, what):
    """A result whose output is looked at: its failure noted, true when it passed."""
    if result.returncode:
        print(result.stdout+result.stderr)
        if FAILURES is None:
            result.check_returncode()
        fail(f'{what} exited {result.returncode}')
        return False
    return True


def wait_all():
    for target in list(PENDING):
        wait_for(target)


# The gate's Rust (docs/NATIVE-RUST.md): one static library, x4mp_gate.lib, built by cargo for the MSVC target and linked
# by zig cc into the DLL and every test program (--rust). no_std, panic=abort: no Rust runtime, no unwinder, nothing
# but kernel32 (already linked). The toolchain is pinned in src/native/rust/rust-toolchain.toml.
RUST = ROOT/'src/native/rust'
RUST_TARGET = 'x86_64-pc-windows-msvc'


def rust_modules(args):
    """The modules built from Rust: modules.txt's defaults, plus --rust-modules, less --c-modules (docs/NATIVE-RUST.md)."""
    listed = []
    path = RUST/'modules.txt'
    if path.exists():
        for line in path.read_text(encoding='utf-8').splitlines():
            line = line.split('#', 1)[0].split()
            if len(line) == 2:
                listed.append((line[0], line[1]))
    def find(name):
        found = [m for m, _ in listed if m == name or Path(m).name == name]
        if len(found) != 1:
            raise SystemExit(f'--rust-modules/--c-modules: "{name}" is not one module of {path}')
        return found[0]
    chosen = {m for m, default in listed if default == 'rust'}
    chosen |= {find(n) for n in args.rust_modules.split(',') if n}
    chosen -= {find(n) for n in args.c_modules.split(',') if n}
    return [m for m, _ in listed if m in chosen], [m for m, _ in listed]


def build_rust():
    """cargo build of src/native/rust; the library's path. CARGO_TARGET_DIR is the caller's, else .local/cargo-target."""
    env = dict(os.environ)
    env.setdefault('CARGO_TARGET_DIR', str(ROOT/'.local/cargo-target'))
    subprocess.run(['cargo', 'build', '--release', '--locked', '--target', RUST_TARGET,
                    '--manifest-path', str(RUST/'Cargo.toml')], check=True, env=env, cwd=RUST)   # cwd: rustup reads rust-toolchain.toml
    return Path(env['CARGO_TARGET_DIR'])/RUST_TARGET/'release'/'x4mp_gate.lib'


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--zig', type=Path, required=True)
    p.add_argument('--test', action='store_true')
    p.add_argument('--native-image', type=Path, help='with --test, verify hook emission against the pinned image read-only')
    p.add_argument('--jobs', type=int, default=min(12, max(1, (os.cpu_count() or 2)//2)),
                   help='compiles run at once (default: half the logical processors, at most 12; 1 = serial)')
    p.add_argument('--rust', action='store_true',
                   help="link the gate's Rust (src/native/rust, docs/NATIVE-RUST.md) into the DLL and every test program")
    p.add_argument('--rust-view-points', action='store_true',
                   help='view points from the Rust port (src/native/rust/view_points) instead of the C module (implies --rust)')
    p.add_argument('--rust-modules', default='',
                   help='comma-separated modules of src/native/rust/modules.txt to build from Rust (names or paths), '
                        'beside those whose default is rust; implies --rust')
    p.add_argument('--c-modules', default='',
                   help='comma-separated modules to build from C although their default is rust')
    args = p.parse_args()
    global POOL
    if args.jobs > 1:
        from concurrent.futures import ThreadPoolExecutor
        POOL = ThreadPoolExecutor(max_workers=args.jobs)
    try:
        build(args, p)
    finally:
        if POOL is not None:
            POOL.shutdown(wait=True, cancel_futures=True)


def build(args, p):
    global FAILURES
    if args.native_image and not args.test:p.error('--native-image requires --test')
    FAILURES = [] if args.test else None
    if args.native_image:   # the evidence checkers map 9.00 RVAs to this image's build (tools/dev/x4_rva_map.py)
        os.environ['X4LAN_NATIVE_IMAGE'] = str(args.native_image.resolve())
    compiler = compiler_path(args.zig)
    out = ROOT/'.local/native-lockstep/build'
    out.mkdir(parents=True, exist_ok=True)
    common = [compiler, 'cc', '-target', 'x86_64-windows-gnu', '-mcx16', '-std=c11',
              '-O2', '-Wall', '-Wextra', '-Werror', '-fms-extensions', '-ffp-contract=off']
    source = ROOT/'src/native/engine'
    common += ['-I', str(source)]   # the modules name each other by their paths from here
    common += [str(source/'determinism/float/portable_rotation.c'), str(ROOT/'src/native/portable_math/portable_math.c'),
               str(ROOT/'src/native/portable_math/portable_decimal.c')]
    common += MONOCYPHER_INCLUDES+MONOCYPHER_SOURCES
    common_c = list(common)   # the C module's flags, for the comparisons with a Rust module
    selected, ported = rust_modules(args)
    args.rust = args.rust or args.rust_view_points or bool(selected)
    if args.rust:
        common += ['-DX4_RUST_BRIDGE', str(build_rust())]
        if ported:   # every ported module's C names have the C module's types (tools/dev/rust_shell.py)
            # zig cc answers -fsyntax-only with FileNotFound: compile to a scratch object at -O0 and drop it.
            flags = [str(a) for a in common_c if not str(a).endswith('.c')]
            check = out/'rust-shell-check.o'
            subprocess.run(flags + ['-O0', '-DX4_RUST_BRIDGE', '-DX4MP_RUST_SHELL_CHECK', '-c', str(source/'core/gate.c'),
                                    '-o', str(check)], check=True)
            check.unlink(missing_ok=True)
    if args.rust_view_points:
        common += ['-DX4MP_RUST_VIEW_POINTS']
    common += ['-DX4MP_RUST_' + Path(m).name.upper() for m in selected]
    if selected:
        print('rust modules:', ' '.join(selected), flush=True)
    compile_(common+['-shared', str(source/'core/gate.c'), '-lbcrypt', '-lws2_32',
                          '-o', str(out/'x4lan_gate_64.dll')], check=True)
    # The relay's wire crypto (tools/dev/native_gate_crypto.py loads it through ctypes).
    compile_(common+['-shared', str(source/'core/net/wire_crypto_lib.c'), '-o', str(out/'x4mp_wire_crypto.dll')], check=True)
    if args.test:
        # Every compile is started here, the longest first; a run below waits for the programs it names.
        compile_(common+[str(source/'core/tests/test_gate.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_gate.exe')], check=True)
        compile_(common+[str(MONOCYPHER/'tests/test.c'), str(MONOCYPHER/'tests/utils.c'),
                              '-o', str(out/'test_monocypher.exe')], check=True)
        compile_(common+[str(source/'core/net/tests/test_wire_crypto.c'), '-o', str(out/'test_wire_crypto.exe')], check=True)
        compile_(common+[str(source/'determinism/float/tests/test_rotation_xml_scope.c'),
                              '-o', str(out/'test_rotation_scope.exe')], check=True)
        compile_(common+[str(source/'determinism/random/world/tests/test_world_find_rng.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_world_find_rng.exe')], check=True)
        compile_(common+[str(source/'diagnostics/world_trace/world_position/tests/test_world_position.c'),str(source/'diagnostics/world_trace/world_position/tests/test_world_position_frame.S'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_world_position.exe')], check=True)
        compile_(common+['-DNDEBUG',str(source/'determinism/random/world/tests/test_world_position_rng.c'),str(source/'diagnostics/world_trace/world_position/tests/test_world_position_frame.S'),
                              str(source/'determinism/random/world/tests/test_world_position_rng_frame.S'),'-lbcrypt','-lws2_32','-o',str(out/'test_world_position_rng.exe')],check=True)
        compile_(common+['-DNDEBUG',str(source/'diagnostics/world_trace/world_position/tests/test_world_safe_position.c'),str(source/'diagnostics/world_trace/world_position/tests/test_world_position_frame.S'),
                              str(source/'diagnostics/world_trace/world_position/tests/test_world_safe_position_frame.S'),'-lbcrypt','-lws2_32','-o',str(out/'test_world_safe_position.exe')],check=True)
        compile_(common+[str(source/'diagnostics/transitions/tests/test_transition.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_transition.exe')], check=True)
        compile_(common+[str(source/'determinism/random/tests/test_creation_forward.c'),
                              '-o', str(out/'test_creation_forward.exe')], check=True)
        compile_(common+['-shared', str(source/'determinism/random/tests/test_creation_rng.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_creation_rng.dll')], check=True)
        compile_(common+['-shared',str(source/'determinism/creation/tests/test_registry_creation.c'),'-lbcrypt','-lws2_32',
                              '-o',str(out/'test_registry_creation.dll')],check=True)
        compile_(common+['-shared',str(source/'determinism/random/tests/test_creation_load.c'),'-lbcrypt','-lws2_32',
                              '-o',str(out/'test_creation_load.dll')],check=True)
        compile_(common+[str(source/'determinism/random/tests/test_actor_unwind.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_actor_unwind.exe')], check=True)
        compile_(common+[str(source/'players/tests/test_player_origin.c'),
                              '-o', str(out/'test_player_origin.exe')], check=True)
        compile_(common+[str(source/'diagnostics/transitions/tests/test_player_getup.c'),
                              '-o', str(out/'test_player_getup.exe')], check=True)
        compile_(common+[str(source/'diagnostics/transitions/tests/test_getup_diagnostic_wire.c'),
                              '-o', str(out/'test_getup_diagnostic_wire.exe')], check=True)
        compile_(common+[str(source/'diagnostics/traces/tests/test_getup_diagnostic_transport.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_getup_diagnostic_transport.exe')], check=True)
        compile_(common+[str(source/'core/net/tests/test_portable_wire.c'),
                              '-o', str(out/'test_portable_wire.exe')], check=True)
        portable = source/'core/net/tests/test_portable_windows.c'
        if portable.exists():
            compile_(common+[str(portable), '-lbcrypt', '-lws2_32',
                                  '-o', str(out/'test_portable_windows.exe')], check=True)
        compile_(common+[str(source/'core/net/tests/test_portable_transport.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_portable_transport.exe')], check=True)
        compile_(common+[str(source/'determinism/float/tests/test_rotation_win.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_rotation_win.exe')], check=True)
        compile_(common+[str(source/'core/net/tests/test_nat.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_nat.exe')], check=True)
        compile_(common+[str(source/'session/tests/test_world_nav.c'), '-lbcrypt', '-lws2_32',
                              '-o', str(out/'test_world_nav.exe')], check=True)
        if args.native_image:
            compile_(common+[str(source/'session/tests/test_world_golden.c'), '-lbcrypt', '-lws2_32',
                                  '-o', str(out/'test_world_golden.exe')], check=True)
        if args.rust:   # the Rust core's own tests
            compile_(common+[str(source/'x4/tests/test_x4_rust.c'), '-lbcrypt', '-lws2_32', '-o', str(out/'test_x4_rust.exe')],
                     check=True)
            compile_(common+[str(source/'x4/tests/test_x4_patch.c'), '-lbcrypt', '-lws2_32', '-o', str(out/'test_x4_patch.exe')],
                     check=True)
        if args.rust_view_points:   # the view points' text from both languages
            dump = source/'determinism/attention/view_points/tests/test_view_points_dump.c'
            compile_(common+[str(dump), '-lbcrypt', '-lws2_32', '-o', str(out/'test_view_points_dump_rs.exe')], check=True)
            compile_(common_c+[str(dump), '-lbcrypt', '-lws2_32', '-o', str(out/'test_view_points_dump_c.exe')], check=True)
        # Monocypher's own test suite and vectors, then our known answers, layouts and fail-closed cases.
        run([str(out/'test_monocypher.exe')], check=True, stdout=subprocess.DEVNULL)
        run([str(out/'test_wire_crypto.exe')], check=True)
        run([str(out/'test_rotation_scope.exe')], check=True)
        gate_env=dict(os.environ,X4LAN_XRCP_EXPORT=str(out/'xrcp-export.bin')) if args.native_image else None
        run([str(out/'test_gate.exe')]+([str(args.native_image.resolve())] if args.native_image else []), check=True,env=gate_env)
        if args.native_image:
            try:
                import capstone  # noqa: F401  (the trampoline proof decodes with capstone)
            except ImportError:
                print('check_exact_reciprocal.py skipped: capstone not installed')
            else:
                run([sys.executable,str(ROOT/'tools/dev/check_exact_reciprocal.py'),'--windows',str(args.native_image.resolve()),
                                '--export',str(out/'xrcp-export.bin')],check=True)
        run([str(out/'test_world_find_rng.exe')]+([str(args.native_image.resolve())] if args.native_image else []), check=True)
        if args.native_image:
            export=out/'position-owned-export.log'
            run([str(out/'test_world_position.exe'),str(args.native_image.resolve()),str(export)], check=True)
            run([sys.executable,str(ROOT/'tools/dev/check_native_world_position.py'),str(export)],check=True)
        if args.native_image:
            export=out/'position-rng-owned-export.log'
            run([str(out/'test_world_position_rng.exe'),str(args.native_image.resolve()),str(export)],check=True)
            run([sys.executable,str(ROOT/'tools/dev/check_native_world_position_rng.py'),str(export)],check=True)
        if args.native_image:
            export=out/'safe-position-owned-export.log'
            run([str(out/'test_world_safe_position.exe'),str(args.native_image.resolve()),str(export)],check=True)
            run([sys.executable,str(ROOT/'tools/dev/check_native_world_safe_position.py'),str(export)],check=True)
        transition_env=dict(os.environ,X4LAN_TRANSITION_QUEUE_DIAG_TEST_LOG=str(out/'transition-queue-diag-owned.log'),
                            X4LAN_TRANSITION_PREBIND_TEST_LOG=str(out/'transition-prebind-owned.log'))
        run([str(out/'test_transition.exe')]+([str(args.native_image.resolve())] if args.native_image else []), check=True,env=transition_env)
        run([sys.executable,str(ROOT/'tools/dev/check_native_transition_queue_diag.py'),transition_env['X4LAN_TRANSITION_QUEUE_DIAG_TEST_LOG']],check=True)
        run([sys.executable,str(ROOT/'tools/dev/check_native_transition_prebind.py'),transition_env['X4LAN_TRANSITION_PREBIND_TEST_LOG']],check=True)
        run([str(out/'test_creation_forward.exe')], check=True)
        if args.native_image:
            run([sys.executable, '-c', 'import ctypes,sys; d=ctypes.CDLL(sys.argv[1]); '
                            'd.creation_rng_test.argtypes=[ctypes.c_char_p]; '
                            'sys.exit(d.creation_rng_test(sys.argv[2].encode()))',
                            str(out/'test_creation_rng.dll'), str(args.native_image.resolve())], check=True)
        if args.native_image:
            result=run([sys.executable,'-B','-c','import ctypes,sys; d=ctypes.CDLL(sys.argv[1]); '
                'd.registry_creation_test.argtypes=[ctypes.c_char_p]; sys.exit(d.registry_creation_test(sys.argv[2].encode()))',
                str(out/'test_registry_creation.dll'),str(args.native_image.resolve())],capture_output=True,text=True)
            (out/'registry-creation-test.txt').write_text(result.stdout+result.stderr)
            if checked(result,'registry_creation_test'):
                print(result.stdout.rstrip().splitlines()[-1])
                run([sys.executable,'-B',str(ROOT/'tests/test_native_registry_creation.py'),
                                '--native-output',str(out/'registry-creation-test.txt')],check=True)
            control=run([sys.executable,'-B','-c','import ctypes,sys; ctypes.CDLL(sys.argv[1]).registry_creation_force_fail()',
                str(out/'test_registry_creation.dll')],capture_output=True,text=True)
            if control.returncode!=97:fail('provisional registry active-CHECK control did not fail')
        if args.native_image:
            result=run([sys.executable,'-B',str(ROOT/'tests/test_native_creation_load.py'),'--native-dll',
                str(out/'test_creation_load.dll'),str(args.native_image.resolve())],capture_output=True,text=True)
            (out/'creation-load-test.txt').write_text(result.stdout+result.stderr)
            if checked(result,'test_native_creation_load.py'):
                print(result.stdout.rstrip().splitlines()[-1])
            control=run([sys.executable,'-B','-c','import ctypes,sys; ctypes.CDLL(sys.argv[1]).creation_load_force_fail()',
                str(out/'test_creation_load.dll')],capture_output=True,text=True)
            if control.returncode!=97:fail('construction Load active-CHECK control did not fail')
        run([str(out/'test_actor_unwind.exe')], check=True)
        run([str(out/'test_player_origin.exe')], check=True)
        run([str(out/'test_player_getup.exe')], check=True)
        run([str(out/'test_getup_diagnostic_wire.exe')], check=True)
        run([sys.executable,str(ROOT/'tools/dev/test_getup_diagnostic_transport.py'),
                        '--exe',str(out/'test_getup_diagnostic_transport.exe'),'--out',str(out/'getup-diagnostic-transport.json')]+
                        (['--status',str(ROOT/'.local/native-lockstep/getup-diagnostic-c-status.txt')] if args.native_image else []),check=True)
        run([str(out/'test_portable_wire.exe')], check=True)
        if portable.exists():
            run([str(out/'test_portable_windows.exe')], check=True)
        run([str(out/'test_portable_transport.exe')], check=True)
        run([str(out/'test_rotation_win.exe')]+([str(args.native_image.resolve())] if args.native_image else []), check=True)
        # NAT traversal for the optional direct player links (roadmap B7): primitives, codecs
        # and core refusals; the simulated-NAT matrix is tests/test_nat_traversal.py.
        run([str(out/'test_nat.exe')], check=True)
        run([str(out/'test_world_nav.exe')]+([str(args.native_image.resolve())] if args.native_image else []), check=True)
        if args.native_image:
            # The synthetic world through the Windows world hash must still print the text the
            # Linux gate is tested against (src/native/engine/linux/test_gate_world_golden.txt).
            golden=out/'world-golden.txt'
            # A Windows checkout (core.autocrlf) turns the file's line ends into CRLF.
            if (run([str(out/'test_world_golden.exe'),str(args.native_image.resolve()),str(golden)],check=True).returncode==0 and
                golden.read_bytes()!=(source/'linux/test_gate_world_golden.txt').read_bytes().replace(b'\r\n',b'\n')):
                fail('Windows world hash text differs from linux/test_gate_world_golden.txt',SystemExit)
        if args.rust:
            run([str(out/'test_x4_rust.exe')], check=True)
            run([str(out/'test_x4_patch.exe')], check=True)
        if args.rust_view_points:
            texts = []
            for variant in ('c', 'rs'):
                result = run([str(out/f'test_view_points_dump_{variant}.exe')], capture_output=True)
                if checked(result, f'test_view_points_dump_{variant}.exe'):
                    (out/f'view-points-dump-{variant}.txt').write_bytes(result.stdout)
                    texts.append(result.stdout)
            if len(texts) == 2:
                if texts[0] != texts[1]:
                    fail('view points text differs between C and Rust (view-points-dump-c.txt, view-points-dump-rs.txt)')
                else:
                    import hashlib
                    lines = texts[0].count(b'\n')
                    print(f'view points text: C and Rust byte-identical, {lines} lines, '
                          f'sha256 {hashlib.sha256(texts[0]).hexdigest()[:16]} PASS')
    wait_all()
    print(out/'x4lan_gate_64.dll')
    if FAILURES:
        print(f'{len(FAILURES)} test failure(s):')
        for what in FAILURES:
            print(f'  {what}')
        raise SystemExit(1)


if __name__ == '__main__':
    main()
