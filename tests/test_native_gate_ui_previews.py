"""The menus' 3D previews in a session (native_gate_ui_replay_core.lua K.previews_off, K.preview_menus; 9 Dec 2026).

X4's previews (the Encyclopedia's entries, the player information's empire, inventory, message and personnel pages, the
timelines menu) make world objects and cutscenes on the viewing client alone: CreateObjectInPresentationCluster puts a
cluster and an object of the entry's macro under the galaxy, the world's step moves them, the menu's cleanup takes them
away; the paint mod preview's InstallPaintMod on that object is even captured for every client. Two games went out of
sync some steps after a player looked at such entries, and two clients reproduced it. A session therefore makes none:
the three globals answer nothing in the menus' environment, the Encyclopedia shows the entry's icon instead. Mocked under
LuaJIT with the stock functions' shape (the stock code tests each answer before it uses it); the game itself is not run
here."""
from pathlib import Path
import sys
import unittest

from lupa.luajit21 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tests'))
import test_native_gate_ui_replay as uirep  # noqa: E402

STOCK = r'''
  made={}
  env.CreateObjectInPresentationCluster=function(macro,cluster) made[#made+1]='object:'..macro;return 'cluster','object' end
  env.CreateCutsceneDescriptor=function(key,refs) made[#made+1]='descriptor:'..key;return 'descriptor' end
  env.StartCutscene=function(desc,texture) made[#made+1]='cutscene:'..tostring(desc);return 7 end
  -- the Encyclopedia's preview as the stock one sets it up (a model, or a real object's orbit), and its icon mode
  ENC={name='EncyclopediaMenu'}
  function ENC.setupRenderTarget(renderobject,isicon,paintmod,iscomponent)
    ENC.asked={renderobject,isicon,paintmod,iscomponent}
    if isicon then ENC.rendertargetmode='icon';return true end
    ENC.rendertargetmode='cutscene'
    if iscomponent then
      ENC.cutscenedesc=env.CreateCutsceneDescriptor('OrbitIndefinitelySlow',{targetobject=renderobject})
      ENC.cutsceneid=env.StartCutscene(ENC.cutscenedesc,'texture')
    else
      ENC.precluster,ENC.preobject=env.CreateObjectInPresentationCluster(renderobject,'cluster_black_wlight_bg_macro')
      if ENC.preobject then
        if paintmod then made[#made+1]='paint:'..paintmod end
        ENC.cutscenedesc=env.CreateCutsceneDescriptor('OrbitIndefinitely',{targetobject=ENC.preobject})
        ENC.cutsceneid=env.StartCutscene(ENC.cutscenedesc,'texture')
      end
    end
    return true
  end
  -- the player information's inventory page: a ware's model, a paint mod on it
  INFO={name='PlayerInfoMenu'}
  function INFO.setupInventoryRenderTarget(ware,ispaintmod)
    INFO.precluster,INFO.preobject=env.CreateObjectInPresentationCluster('ship_macro','cluster_black_wlight_bg_macro')
    if INFO.preobject then
      if ispaintmod then made[#made+1]='paint:'..ware end
      INFO.cutsceneid=env.StartCutscene(env.CreateCutsceneDescriptor('OrbitIndefinitely',{targetobject=INFO.preobject}),'texture')
    end
    return true
  end
  MENUS={ENC,INFO}
  function preview_session(slot,previews)
    return X4LAN_UI_REPLAY_CORE.session{gate=gate,C=C,env=env,log=log,mask=7,slot_ships=function() return SLOT_SHIPS end,
      own_slot=slot,slots=8,menus=function() return MENUS end,previews=previews}
  end
'''


def runtime():
    lua, g = uirep.client()
    lua.execute(STOCK)
    return lua, g


class PreviewTests(unittest.TestCase):
    def test_a_session_makes_no_preview_object_or_cutscene(self):
        """Slots 1, 2, 3 and 8: the Encyclopedia's model, a real object's orbit, the inventory page's paint mod preview:
        no object, no descriptor, no cutscene, no paint call; the menus go on (each answer was tested by the stock code)
        and the Encyclopedia was asked for its icon; one row says the previews are off, one per refused global."""
        for slot in (1, 2, 3, 8):
            lua, g = runtime()
            lua.execute(f"S=preview_session({slot});S.frame(10)")
            lua.execute("a=ENC.setupRenderTarget('ship_macro',false,'paintmod_01',false)")
            lua.execute("b=ENC.setupRenderTarget('100',false,nil,true)")
            lua.execute("c=INFO.setupInventoryRenderTarget('paintmod_02',true)")
            self.assertTrue(g.a and g.b and g.c, slot)
            self.assertEqual(list(g.made.values()), [], slot)
            self.assertEqual(lua.eval('ENC.asked[2]'), True)               # the icon mode
            self.assertEqual(lua.eval('ENC.rendertargetmode'), 'icon')
            self.assertIsNone(g.INFO.preobject)
            # the stock code's own calls of the three globals (a model the menu would make): nothing comes back
            lua.execute("p,o=env.CreateObjectInPresentationCluster('x','y');d=env.CreateCutsceneDescriptor('k',{});s=env.StartCutscene('d','t')")
            self.assertIsNone(g.p)
            self.assertIsNone(g.o)
            self.assertIsNone(g.d)
            self.assertIsNone(g.s)
            logs = uirep.values(g.logs)
            self.assertIn('UI_PREVIEWS_OFF functions=3', logs)
            self.assertIn('UI_PREVIEW_ICON menu=EncyclopediaMenu', logs)
            for name in ('CreateObjectInPresentationCluster', 'CreateCutsceneDescriptor', 'StartCutscene'):
                self.assertEqual(sum(row.startswith('UI_PREVIEW_OFF name='+name+' calls=1 ') for row in logs), 1, (slot, name))

    def test_once_per_lua_state_and_the_engine_test_keeps_x4s_previews(self):
        lua, g = runtime()
        lua.execute("S=preview_session(2);S2=preview_session(3);S.frame(10);S2.frame(10)")
        self.assertEqual(sum(row.startswith('UI_PREVIEWS_OFF') for row in uirep.values(g.logs)), 1)
        self.assertTrue(lua.eval("ENC.x4lan_preview_icon~=nil and ENC.setupRenderTarget~=ENC.x4lan_preview_icon"))
        lua2, g2 = runtime()
        lua2.execute("S=preview_session(2,true);S.frame(10);ENC.setupRenderTarget('ship_macro',false,nil,false)")
        self.assertEqual(list(g2.made.values()), ['object:ship_macro', 'descriptor:OrbitIndefinitely', 'cutscene:descriptor'])
        self.assertFalse(any('UI_PREVIEW' in row for row in uirep.values(g2.logs)))

    def test_the_probe_session_has_the_previews_off_by_default(self):
        """The probe gives the replay session no previews option: the default (off in every session)."""
        probe = (ROOT/'tools/dev/native_gate_probe.lua').read_text(encoding='utf-8')
        self.assertNotIn('previews=true', probe)


if __name__ == '__main__':
    unittest.main()
