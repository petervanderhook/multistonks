// Complete original event bodies. Admission still requires the exact retained
// controller/cursor Self, current runtime ownership and normal engine dispatch.
// These fingerprints never grant script replay, clock writes or actor readiness.
constexpr Pin RetainedOuterEventPins[]{
 {"gml_Object_o_control_Step_0",0x1ca78b0,0x1ca7530,26998,"8c534e1581be12c6a60b3db34b683d9694ea87452a2fc1c2de8a43767c1357d8","b2a8fe0a19ba0c26aa49f55e360ad4fb055aef00629480fc0c63833d37ac2e7d"},
 {"gml_Object_o_control_Alarm_1",0x1c8d590,0x1c8d210,76432,"f335ed2308108a1df03be7212af18ab0529e30a466b6fb1241f82745a6fe9a4a","1f698fa7f828adfad52eff9e5eabcdd6470923a05a4f827b74470ad2c4e86db1"},
 {"gml_Object_o_cursor_Step_1",0x2036ac0,0x2035640,23450,"c898627ac64c77eaf2533076de41460cbfc70804566bd20e68f61a4cfd2dd2c0","1188860c211d760286d916725bb827b51e30ab403d849272239b27880f058edd"},
};
// Other10 mixes shared world and personal settlement. A host-only natural child
// of the admitted real Step is permitted; no independent guest day is implied.
constexpr Pin RetainedSettlementGog{
 "gml_Object_o_control_Other_10",0x1cc16d0,0x1cc16d0,1742416,
 "c363bd23202ccdf0e2ad8757b30bf4e462841e81dd1dc502b5f3255a660dae0f",
 "c363bd23202ccdf0e2ad8757b30bf4e462841e81dd1dc502b5f3255a660dae0f"};
constexpr Pin RetainedSettlementSteam{
 "gml_Object_o_control_Other_10",0x1cc1350,0x1cc1350,1742416,
 "7445bbd72b49c106d9b12a28644300199c7f88f4e08d5ec8ccd3d7cd7a73b40c",
 "7445bbd72b49c106d9b12a28644300199c7f88f4e08d5ec8ccd3d7cd7a73b40c"};
