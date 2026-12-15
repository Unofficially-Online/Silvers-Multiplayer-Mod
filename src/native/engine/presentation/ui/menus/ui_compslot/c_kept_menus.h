/* Console menus require a walking guest. All players may open Info and Trade. */
typedef struct {
    uint32_t klass;
    int on_foot;
    const char *name, *menu;
} uics_menu_row;
static const uics_menu_row uics_local_menus[] = {
        {UICS_CLASS_WORKBENCH, 1, "ActivateInventoryWorkbenchAction", "CraftingMenu"},
        {UICS_CLASS_MOD_BENCH, 1, "ActivateWorkbenchAction", "ShipConfigurationMenu"},
        {UICS_CLASS_INVENTORY_CONSOLE, 1, "ActivateInventoryConsoleAction", "InventoryTraderMenu"},
        {UICS_CLASS_MAP_CONSOLE, 1, "ActivateMapConsoleAction", "MapMenu"},
        {UICS_CLASS_SHIP_CONSOLE, 1, "ActivateShipConsoleAction", "InteractMenu"},
        {UICS_CLASS_VENTURE_CONSOLE, 1, "ActivateVentureConsoleAction", "MapMenu"},
        {UICS_CLASS_EDITOR_CONSOLE, 1, "ActivateStationEditorConsoleAction", "MapMenu"},
        {UICS_CLASS_INFO, 0, "InfoAction", "MapMenu"},
        {UICS_CLASS_CONTAINER_TRADE, 0, "ContainerTradeAction", "MapMenu"}};
#define UICS_LOCAL_MENUS (sizeof(uics_local_menus) / sizeof(*uics_local_menus))
static const uics_menu_row *uics_menu_row_of(uint32_t klass) {
    for (unsigned i = 0; i < UICS_LOCAL_MENUS; i++) {
        if (uics_local_menus[i].klass == klass) {
            return &uics_local_menus[i];
        }
    }
    return NULL;
}
/* -1 absent, 0 any slot, 1 on foot. The same release rows feed both implementations. */
static int uics_menu_kind(uint32_t klass) {
    const uics_menu_row *row = uics_menu_row_of(klass);
    return row ? row->on_foot : -1;
}
/* The counter of an action run as X4's own on this client. */
__attribute__((unused)) static volatile LONG64 *uics_local_counter(uint32_t klass) {
    return klass == UICS_CLASS_HACK   ? &uics_hack_menus
           : klass == UICS_CLASS_SCAN ? &uics_scans
           : uics_menu_row_of(klass)  ? &uics_consoles
                                      : &uics_menus;
}
