"""What a game without mods is made of, as one tree of this repository makes it (docs/MODS.md: "no mod picked: as before").

    python tools/dev/mods_none_probe.py <tree root> <work folder>

Imports the launcher and the session tools from <tree root> (this checkout, or another commit's files exported there) and
prints JSON of everything a hosted game's files take from the mods feature, for a synthetic X4 folder that has a mod
installed but not picked: our extension's content.xml (extension.compose: plain and story overlays), the junctions of a
game view (game.create_view), the profile's extension list and content.xml (game.dlc_ids, profile.content_xml), the
catalogs the start reader unpacks (gamedata.catalogs), the hosted-start table of a synthetic catalog
(hoststarts.table), the session keys (netkit.host_session_key) and the new-session command (netkit.new_session_command).
tests/test_launcher_mods_none.py compares two trees' output byte for byte. Paths are written relative to <work folder>.
No X4, nothing outside <work folder> is written."""
import json
import os
from pathlib import Path
import shutil
import sys

PROBE_VERSION = 1


def rel(path, work):
    return Path(path).resolve().relative_to(work).as_posix()


def fake_game(root):
    """An X4 folder: the exe, two catalogs, an official DLC, a mod in extensions/ (installed, not picked) and a Workshop
    item in the library's workshop folder (not picked either)."""
    install = root / 'steamapps' / 'common' / 'X4 Foundations'
    (install / 'extensions' / 'ego_dlc_split').mkdir(parents=True)
    (install / 'X4.exe').write_bytes(b'MZ')
    for name in ('01.cat', '01.dat', '02.cat', '02.dat'):
        (install / name).write_bytes(b'')
    (install / 'extensions' / 'ego_dlc_split' / 'content.xml').write_text('<content id="ego_dlc_split" version="900"/>')
    (install / 'extensions' / 'ego_dlc_split' / 'ext_01.cat').write_bytes(b'')
    mod = install / 'extensions' / 'after_the_fall'
    mod.mkdir()
    (mod / 'content.xml').write_text('<content id="ws_3306781107" name="A mod" version="315" save="0"/>')
    (mod / 'ext_01.cat').write_bytes(b'')
    item = root / 'steamapps' / 'workshop' / 'content' / '392160' / '1234567'
    item.mkdir(parents=True)
    (item / 'content.xml').write_text('<content id="some_mod" name="Another mod" version="2"/>')
    (item / 'ext_01.cat').write_bytes(b'')
    return install


def probe(tree, work):
    from lockstep.launcher import extension, game, gamedata, hoststarts, netkit, profile
    out = {'probe': PROBE_VERSION}
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)
    install = fake_game(work / 'library')

    # our extension's content.xml as compose writes it (a plain overlay and one with the story scripts)
    scenarios = __import__('native_gate_scenarios')
    for kind in ('plain', 'story'):
        overlay = work / f'overlay-{kind}'
        (overlay / 'ui').mkdir(parents=True)
        (overlay / 'ui.xml.files').write_text('')
        (overlay / 'ui' / 'config.lua.append').write_text('')
        if kind == 'story':
            story = overlay / extension.STORY_MD
            story.parent.mkdir(parents=True, exist_ok=True)
            story.write_text('<mdscript/>')
        scenarios.write_manifest(overlay)
        target = extension.compose(overlay, work / f'ext-{kind}', 1, 47000, 'token', 2)
        out[f'content_{kind}'] = (target / 'content.xml').read_text()

    # a game view: what it links (junctions recorded, made as copies so that the profile's list can read them)
    made = []

    def junction(source, target):
        made.append([rel(source, work), rel(target, work)])
        if Path(source).name in ('extensions',) or Path(target).parent.name == 'extensions':
            shutil.copytree(source, target)
        else:
            Path(target).mkdir(parents=True)
    view = work / 'view'
    game.create_view(install, view, junction=junction)
    out['view_links'] = sorted(made)
    out['view_extensions'] = sorted(p.name for p in (view / 'extensions').iterdir())
    ids = [*game.dlc_ids(view), extension.EXTENSION_ID]
    out['profile_ids'] = ids
    out['profile_content'] = profile.content_xml(ids)
    out['catalogs'] = [[name, rel(path, work)] for name, path in gamedata.catalogs(install)]
    out['extra_folders'] = game.extra_folders()

    # the hosted-start table of a synthetic catalog (the tests' stock data)
    import test_native_gate_session_start as stock
    rows, refused = hoststarts.table(stock.catalog_in(work / 'catalog'), {})
    out['host_starts'] = rows
    out['host_refused'] = refused

    # the hosted session's key and its new-session command
    class Kit:
        gate_dll = None
    out['keys'] = [netkit.host_session_key(Kit, players, mode, start, opened)
                   for players, mode, start, opened in ((2, 'coop', 'x4ep1_gamestart_discover', ()),
                                                        (4, 'factions', 'x4ep1_gamestart_terran1', (3, 4)))]
    kit = type('Kit', (), {'gate_dll': work / 'g.dll'})
    command = netkit.new_session_command(kit, 3, 'coop', 'x4ep1_gamestart_terran1', work / 'session', open_slots=(3,),
                                         story=True)
    out['new_session'] = [part.replace(str(work), '<work>').replace(str(tree), '<tree>') for part in command[1:]]
    return out


if __name__ == '__main__':
    tree_root, work_root = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    for key in [k for k in os.environ if k.startswith(('X4LS_', 'X4MP_', 'X4LAN_'))]:
        del os.environ[key]   # nothing of this PC's launcher setup: the same inputs for every tree
    sys.path[:0] = [str(tree_root / 'src'), str(tree_root / 'tools/dev'), str(tree_root / 'tools'), str(tree_root / 'tests')]
    print(json.dumps(probe(tree_root, work_root), indent=1, sort_keys=True))
