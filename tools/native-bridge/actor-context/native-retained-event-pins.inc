// Complete original event bodies. Admission still requires the exact retained
// controller/cursor Self, current runtime ownership and normal engine dispatch.
// These fingerprints never grant script replay, clock writes or actor readiness.
constexpr Pin RetainedOuterEventPins[]{
 {"gml_Object_o_control_Step_0",0x1c03ac0,0x1c36c60,26998,"da1d32436704a36a1c2095bca840ecd89660b299cf1c90bf8e39256ea225955e","31fff14ee9b9cdec65258b99779df54e3caec41082207950b864969d6b162663"},
 {"gml_Object_o_control_Alarm_1",0x1be97a0,0x1c1c940,76432,"f2dd6f20dcccd8bcab0b51f059adf0791f39026be89a24f42124adf35684a717","75dab6595bb22173d19fa0b82a57697f8e2eb6db1e43cc1f93a6c343acf2de8b"},
 {"gml_Object_o_cursor_Step_1",0x1f92f30,0x1fc4810,23338,"7bbc8dda58419fb99420e7d0c69dcadc95d5477aa26847aa840c4f59c1669c22","4657391c9177a7b87b3a7e84c220dc45e1ae76f3ba8b4c142f878bd8eaec3b9a"},
};
// Other10 mixes shared world and personal settlement. A host-only natural child
// of the admitted real Step is permitted; no independent guest day is implied.
constexpr Pin RetainedSettlementGog{
 "gml_Object_o_control_Other_10",0x1c1d8e0,0x1c1d8e0,1743620,
 "85cbea458f4544e330fbe32a5ab6c2c6b80a16d2e0a883c2f75afb6cd6805fc5",
 "85cbea458f4544e330fbe32a5ab6c2c6b80a16d2e0a883c2f75afb6cd6805fc5"};
constexpr Pin RetainedSettlementSteam{
 "gml_Object_o_control_Other_10",0x1c50a80,0x1c50a80,1741636,
 "baadb50a38c2e633564473352c48782774badf40329866f72cacc6a6a6e20168",
 "baadb50a38c2e633564473352c48782774badf40329866f72cacc6a6a6e20168"};
