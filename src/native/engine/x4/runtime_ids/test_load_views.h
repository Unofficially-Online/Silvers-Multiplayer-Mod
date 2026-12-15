/* HUD messages have two direct view calls. Their callers, neighboring instructions and UI calls stay
 * shared. */
TEST_RID_ROUTE(RID_ROUTE_VIEW, 0xaddb73);
TEST_RID_ROUTE(RID_ROUTE_VIEW, 0xae885a);
TEST_RID_ROUTE(RID_ROUTE_SHARED, 0xaddb74);
TEST_RID_ROUTE(RID_ROUTE_SHARED, 0xada800);
TEST_RID_ROUTE(RID_ROUTE_SHARED, 0xaddb73, 0xada912);
TEST_RID_ROUTE(RID_ROUTE_SHARED, 0xac472d);
