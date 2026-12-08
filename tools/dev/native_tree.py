"""The native engine's source tree, for tools that read the gate's sources (src/native/engine, src/native/README.md).

Folders by purpose; a module's tests in the tests/ folder beside it, its Lua methods in the lua/ folder beside it
(module headers too: core/gate.c includes them); linux/ is the frozen Linux gate.
  module_headers(): every module header of the Windows gate (not linux/, not tests/), sorted by path
  gate_sources(): those and core/gate.c, the one translation unit that includes them
  test_sources(): the test programs and test headers (the files in tests/ folders)
  relative(path): a path as the tools print it, from src/native/engine ('players/slots/pilot_slots.h'); for a copy
    outside this checkout, its path after src/native/engine/, else its file name
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENGINE = ROOT / 'src/native/engine'
GATE = 'core/gate.c'
# The portable rotation library beside the modules (built into the gate as its own unit): no module, its digests
# are no X4 pins.
NOT_MODULES = {'determinism/float/portable_rotation.h', 'determinism/float/portable_import_capability.h',
               'determinism/float/rotation_xml_input.h', 'determinism/float/rotation_xml_scope.h'}


def relative(path, engine=ENGINE):
    """From the engine; a copy elsewhere (a temporary checkout of another revision, a single file) by its path after
    src/native/engine/ when it has one, else by its file name."""
    path = Path(path)
    try:
        return path.relative_to(engine).as_posix()
    except ValueError:
        pass
    posix = path.as_posix()
    marker = '/src/native/engine/'
    return posix.split(marker, 1)[1] if marker in posix else path.name


def _parts(path, engine):
    return Path(path).relative_to(engine).parts


def module_headers(engine=ENGINE):
    engine = Path(engine)
    return sorted(p for p in engine.rglob('*.h') if _parts(p, engine)[0] != 'linux'
                  and 'tests' not in _parts(p, engine)[:-1] and relative(p, engine) not in NOT_MODULES)


def gate_sources(engine=ENGINE):
    engine = Path(engine)
    if (engine / 'lockstep_gate.c').exists():   # a tree from before the move (one flat folder), as tools read it then
        library = engine.parent / 'x4'
        x4 = sorted(library.rglob('*.h')) if (library / 'x4.h').exists() else []
        return sorted(engine.glob('lockstep_*.h')) + [engine / 'lockstep_gate.c'] + x4
    gate = engine / GATE
    return module_headers(engine) + ([gate] if gate.exists() else [])


def test_sources(engine=ENGINE, suffixes=('.h', '.c', '.S')):
    engine = Path(engine)
    return sorted(p for p in engine.rglob('*') if p.suffix in suffixes and _parts(p, engine)[0] != 'linux'
                  and 'tests' in _parts(p, engine)[:-1])
