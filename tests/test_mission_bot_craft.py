"""Rules craft and craft_bench (tools/dev/native_gate_bot_craft.lua). Mocked: tests/mission_bot_harness.py plus the
crafting world below (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# The craftable wares (GetWares + GetWareData), the player's inventory (INV), the bench menu (MENU, shown once opened
# while W.shows), the inventory family (FAMILY: its scope records RemoveInventory/AddInventory, a capture while
# W.captures), the objective reader's exports, and the tutorial's texts (ReadText 30197).
CRAFT_WORLD = r'''
      W.objtype='craft'
      W.step=3
      W.action=''
      W.shows=true
      W.captures=true
      W.onfoot=false
      CRAFT={
        {'inv_securitydecryptionsystem','Security Decryption System',
          {{ware='inv_agidevice_02',amount=5},{ware='inv_decryptionmodule',amount=1}},'generalitem'},
        {'inv_decryptionsystem_part','Decryption System',{{ware='inv_interfaceunit',amount=1}},'generalitem'},
        {'inv_decryptionmodule','Decryption Module',{{ware='inv_interfaceunit',amount=2}},'generalitem'},
        {'inv_plain','Plain Item',{},'generalitem'}}
      INV={}
      local function recipe(ware)
        for _,entry in ipairs(CRAFT) do
          if entry[1]==ware then return entry end
        end
      end
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetMissionIDDetails=function(m) return {activeBriefingStep=W.step,numBriefingObjectives=4} end
      C.GetMissionObjectiveStep3=function(m,i) return {actiontext=W.action} end
      C.GetNumWares=function(tags,research,owner,exclude) return #CRAFT end
      C.GetWares=function(result,count,tags,research,owner,exclude)
        for i,entry in ipairs(CRAFT) do result[i-1]=entry[1] end
        return #CRAFT
      end
      C.GetPlayerOccupiedShipID=function() if W.onfoot then return 0ULL end;return 555ULL end
      env.GetWareData=function(ware,...)
        local keys={...}
        if keys[1]=='transport' then return ware:find('^inv_') and 'inventory' or 'container' end
        local entry=recipe(ware)
        local out={}
        for i,key in ipairs(keys) do
          if key=='name' then out[i]=entry and entry[2] or ('Ware '..ware)
          elseif key=='resources' then out[i]=entry and entry[3] or {}
          elseif key=='groupID' then out[i]=entry and entry[4] or nil end
        end
        return unpack(out,1,#keys)
      end
      env.GetPlayerInventory=function() return INV end
      env.HasAllResourcesToCraft=function(entity,ware,amount)
        for _,resource in ipairs(recipe(ware)[3]) do
          if ((INV[resource.ware] or {}).amount or 0)<resource.amount*amount then return false end
        end
        return true
      end
      MENU={name='CraftingMenu',shown=false,inventoryData={},category='luxuryitem',
        craftable={generalitem={{ware='inv_securitydecryptionsystem'}}}}
      local stock_button=function() note('stock_click') end
      MENU.x4lan_inventory_stock={buttonInventoryCraft=stock_button}
      MENU.buttonInventoryCraft=function()
        note('bench_click:'..MENU.category..':'..MENU.inventoryData.craftWare[1]..':'..MENU.inventoryData.craftAmount)
        if W.captures then FAMILY.captured=FAMILY.captured+1 end
      end
      env.Menus={MENU}
      env.OpenMenu=function(name,param) note('open:'..name);if W.shows then MENU.shown=true end end
      env.Helper={closeMenu=function(menu,how) note('close:'..menu.name..':'..how);menu.shown=false end}
      FAMILY={captured=0}
      FAMILY.script_scope=function(kind,fn)
        local remove=env.RemoveInventory
        local add=env.AddInventory
        env.RemoveInventory=function(entity,ware,amount) note('rec_remove:'..ware..'='..amount) end
        env.AddInventory=function(entity,ware,amount) note('rec_add:'..ware..'='..amount)
          if W.captures then FAMILY.captured=FAMILY.captured+1 end
        end
        note('scope:'..kind)
        fn()
        env.RemoveInventory=remove
        env.AddInventory=add
      end
      env.RemoveInventory=function() note('DIRECT_REMOVE') end
      env.AddInventory=function() note('DIRECT_ADD') end
      env.ReadText=function(page,id)
        if page==30197 and id==16 then return 'Crafting' end
        if page==30197 and id==18 then return 'Interact with Crafting Bench' end
        return 'Deliver...'
      end
'''

PRODUCT = 'inv_securitydecryptionsystem'


def craft_bot(family=True, **world):
    world.setdefault('target', 0)
    world.setdefault('maintype', 'plot')
    world.setdefault('subtype', 'plot')
    world.setdefault('text', 'Security Decryption System')
    world.setdefault('cur', 0)
    world.setdefault('max', 0)
    lua, g = bot(CRAFT_WORLD, **world)
    if family:
        lua.execute('tools.session={inventory=FAMILY}')
    if not world.get('wrapped', True):
        lua.execute('MENU.buttonInventoryCraft=MENU.x4lan_inventory_stock.buttonInventoryCraft')   # the family is not armed
    return lua, g


def hold(lua, **wares):
    for ware, amount in wares.items():
        lua.execute('INV.%s={amount=%d}' % (ware, amount))


class CraftTests(unittest.TestCase):
    """native_gate_bot_craft.lua, rule craft: a craft step's product from the objective's text, the ingredients by the
    item cheat, then the bench's Craft button, the family's scripted craft, the product cheat, each when the one before
    left the product where it was."""

    def test_bench_way_gives_the_ingredients_opens_the_bench_clicks_craft_and_closes_it(self):
        lua, g = craft_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=craft_give_inv_agidevice_02=5_inv_decryptionmodule=1_for=%s_x1_way=bench' % PRODUCT, row)
        self.assertEqual(calls(g, 'ui:'), ['ui:BotGive:inv_agidevice_02=5:item', 'ui:BotGive:inv_decryptionmodule=1:item'])
        self.assertEqual(calls(g, 'toggle'), [])                  # the place rule's guidance is not flown
        hold(lua, inv_agidevice_02=5, inv_decryptionmodule=1)     # the cheat's MD gave them
        self.assertIn('action=craft_open_bench_for=%s_x1' % PRODUCT, lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'open'), ['open:CraftingMenu'])
        self.assertIn('action=craft_bench_%s_x1_captured' % PRODUCT, lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'bench_click'), ['bench_click:generalitem:%s:1' % PRODUCT])
        self.assertIn('action=craft_wait_product_%s_x1_n=1' % PRODUCT, lua.eval('reading(40)'))
        hold(lua, **{PRODUCT: 1})                                 # the applied craft event
        self.assertIn('action=craft_made_%s=1_close_bench' % PRODUCT, lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'close'), ['close:CraftingMenu:close'])
        self.assertEqual(calls(g, 'DIRECT'), [])                  # never the inventory functions outside a scope
        self.assertIn('action=craft_done_wait_n=1', lua.eval('reading(60)'))

    def test_held_ingredients_are_not_given_again(self):
        lua, g = craft_bot()
        hold(lua, inv_agidevice_02=5, inv_decryptionmodule=1)
        self.assertIn('action=craft_open_bench', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:'), [])

    def test_the_count_left_multiplies_the_ingredients(self):
        lua, g = craft_bot(cur=1, max=3)
        hold(lua, inv_agidevice_02=4)
        row = lua.eval('reading(10)')
        self.assertIn('give_inv_agidevice_02=6_inv_decryptionmodule=2_for=%s_x2' % PRODUCT, row)

    def test_an_unwrapped_bench_button_is_not_clicked_and_the_family_scope_crafts(self):
        lua, g = craft_bot(wrapped=False)
        hold(lua, inv_agidevice_02=5, inv_decryptionmodule=1)
        lua.eval('reading(10)')
        self.assertIn('action=craft_next_way=scope_why=bench_not_captured', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'stock_click'), [])
        self.assertIn('action=craft_scope_%s_x1_captured' % PRODUCT, lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'scope:') + calls(g, 'rec_'),
                         ['scope:craft', 'rec_remove:inv_agidevice_02=5', 'rec_remove:inv_decryptionmodule=1',
                          'rec_add:%s=1' % PRODUCT])

    def test_no_product_after_a_way_tries_the_next_and_the_last_is_the_product_cheat(self):
        lua, g = craft_bot(captures=True)
        hold(lua, inv_agidevice_02=5, inv_decryptionmodule=1)
        lua.eval('reading(10)')                                   # open
        lua.eval('reading(20)')                                   # click
        lua.eval('reading(30)')
        lua.eval('reading(40)')
        self.assertIn('action=craft_next_way=scope_why=bench_no_product', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'close'), ['close:CraftingMenu:close'])
        self.assertIn('action=craft_scope', lua.eval('reading(60)'))
        lua.eval('reading(70)')
        lua.eval('reading(80)')
        self.assertIn('action=craft_next_way=product_why=scope_no_product', lua.eval('reading(90)'))
        self.assertIn('action=craft_product_give_%s_x1' % PRODUCT, lua.eval('reading(100)'))
        self.assertEqual(calls(g, 'ui:BotGive:%s' % PRODUCT), ['ui:BotGive:%s=1:item' % PRODUCT])

    def test_a_refused_capture_goes_on_at_once(self):
        lua, g = craft_bot(captures=False, wrapped=False)
        hold(lua, inv_agidevice_02=5, inv_decryptionmodule=1)
        lua.eval('reading(10)')
        lua.eval('reading(20)')                                   # bench not captured -> scope
        self.assertIn('action=craft_next_way=product_why=scope_refused', lua.eval('reading(30)'))

    def test_without_the_inventory_family_only_the_product_cheat_is_used(self):
        lua, g = craft_bot(family=False)
        self.assertIn('action=craft_product_give_%s_x1' % PRODUCT, lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:'), ['ui:BotGive:%s=1:item' % PRODUCT])
        self.assertEqual(calls(g, 'open'), [])

    def test_ingredients_that_never_arrive_are_given_again_then_the_next_way(self):
        lua, g = craft_bot()
        self.assertIn('craft_give', lua.eval('reading(10)'))
        self.assertIn('craft_wait_ingredients_for=%s_x1_n=1' % PRODUCT, lua.eval('reading(20)'))
        lua.eval('reading(30)')
        self.assertIn('craft_wait_ingredients_again', lua.eval('reading(40)'))
        self.assertIn('craft_give', lua.eval('reading(50)'))
        lua.eval('reading(60)')
        lua.eval('reading(70)')
        self.assertIn('craft_next_way=scope_why=no_ingredients', lua.eval('reading(80)'))
        self.assertEqual(len(calls(g, 'ui:BotGive:inv_agidevice_02')), 2)

    def test_the_longest_name_in_the_text_is_the_product(self):
        lua, g = craft_bot(text='Craft: Security Decryption System')
        self.assertIn('for=%s_x1' % PRODUCT, lua.eval('reading(10)'))

    def test_the_step_action_text_names_the_product_when_the_objective_text_does_not(self):
        lua, g = craft_bot(text='Craft', action='Decryption Module')
        self.assertIn('give_inv_interfaceunit=2_for=inv_decryptionmodule_x1', lua.eval('reading(10)'))

    def test_another_objective_type_is_not_taken(self):
        lua, g = craft_bot(objtype='flyto')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:'), [])

    def test_a_craft_step_naming_nothing_craftable_is_left_to_the_other_rules(self):
        lua, g = craft_bot(text='Plain Item')                     # a ware without a recipe
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:'), [])


class CraftBenchTests(unittest.TestCase):
    """native_gate_bot_craft.lua, rule craft_bench: the platform tutorial's crafting step opens and closes the bench."""

    def tutorial(self, **world):
        world.setdefault('objtype', 'custom')
        world.setdefault('maintype', 'tutorial')
        world.setdefault('subtype', 'tutorial')
        world.setdefault('text', 'Interact with Crafting Bench')
        world.setdefault('action', 'Crafting')
        world.setdefault('onfoot', True)
        return craft_bot(**world)

    def test_the_bench_is_opened_then_closed_and_not_opened_again_once_the_step_is_wiped(self):
        lua, g = self.tutorial()
        self.assertIn('action=bench_open_CraftingMenu_n=1', lua.eval('reading(10)'))
        self.assertIn('action=bench_closed_CraftingMenu', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'open') + calls(g, 'close'), ['open:CraftingMenu', 'close:CraftingMenu:close'])
        g.W.text = ''                                             # objective.none: the step's action text stays
        g.W.objtype = 'none'
        for tick in (30, 40, 50, 60):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'open'), ['open:CraftingMenu'])  # a reopen would remove hint 3620

    def test_the_objective_still_naming_the_step_after_the_close_opens_it_again(self):
        lua, g = self.tutorial()
        lua.eval('reading(10)')
        lua.eval('reading(20)')
        lua.eval('reading(30)')
        lua.eval('reading(40)')
        self.assertIn('action=bench_open_CraftingMenu_n=2', lua.eval('reading(50)'))

    def test_the_action_text_of_a_custom_step_is_enough_to_start(self):
        lua, g = self.tutorial(text='')
        self.assertIn('action=bench_open_CraftingMenu_n=1', lua.eval('reading(10)'))

    def test_the_action_text_alone_without_a_custom_objective_is_not_taken(self):
        lua, g = self.tutorial(text='', objtype='none')
        self.assertIn('action=wait', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'open'), [])

    def test_a_menu_that_does_not_show_is_opened_again(self):
        lua, g = self.tutorial(shows=False)
        lua.eval('reading(10)')
        self.assertIn('action=bench_wait_shown_n=1', lua.eval('reading(20)'))
        lua.eval('reading(30)')
        self.assertIn('action=bench_not_shown_again', lua.eval('reading(40)'))
        self.assertIn('action=bench_open_CraftingMenu_n=2', lua.eval('reading(50)'))

    def test_another_tutorial_step_is_not_taken(self):
        lua, g = self.tutorial(text='Traders', action='Traders')
        self.assertIn('action=wait', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'open'), [])


if __name__ == '__main__':
    unittest.main()
