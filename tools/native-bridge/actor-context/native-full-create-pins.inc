// Separate complete source bodies: the two editions have different lengths.
// Disposable full-constructor observation only; no production factory grant.
constexpr Pin FullCreateGog{
 "gml_Object_o_control_Create_0",0x1c6b330,0x1c6b330,135288,
 "f65fd8c466ffc7876d50d97d84505c4d63744772b738c758102d15b1566d572e",
 "f65fd8c466ffc7876d50d97d84505c4d63744772b738c758102d15b1566d572e"};
constexpr Pin FullCreateSteam{
 "gml_Object_o_control_Create_0",0x1c6afb0,0x1c6afb0,135288,
 "3f278c554bcc72e228644f1b3767336fbd7b137de69a70d89dccd884fe58d262",
 "3f278c554bcc72e228644f1b3767336fbd7b137de69a70d89dccd884fe58d262"};

// Exact internal metadata field installation from the native Global bootstrap.
// Bootstrap is a 61-byte source prefix, not a claimed complete function.
constexpr Pin FullCreateObjectBootstrapPins[]{
 {"object_add",0x2359850,0x2357200,145,"0ab9893860aefdd41ac5bb4b89ee85dec3f7a77ced48a99e8d7c41290b0dafa1","57087266cc0790a0abba5da37365e1aaf11a3fdf3d5517b5bcc0e16a060ca076"},
 {"object_container_bootstrap",0x2393871,0x2391221,61,"fef5319b3d1d7f73390e83776f1812e6c3e13ab24921811a0c5c003a4a690461","fe9e57ae015b8922ef57dcd7d224650818d3e9b254912eabc6efc0d62d029302"},
};
// Layout/correspondence anchors for the read-only cold ScriptRef census.
constexpr Pin ColdObjectPins[]{
 {"compiled_script_ref_create",0x237a7b0,0x2378160,220,"5a11e97095313a0405d462223b8f344c1eb893b281d6b0135c998c19ae7ba5ab","a8a6f96234eb42ad130c50472096ffe125ae13df3bc8f0f2494dafd01c11519b"},
 {"static_from_script_index",0x2379cb0,0x2377660,513,"0843b1ff521eaf0e069f194d3a22def52f95f683e636f481e3c05f675c6b1464","763b5c58c7b54e37fa8dad88ea74f812d16e95e8f19d91f74791477d07daa044"},
};

// Native lifecycle initialization precedes the main Create body.
constexpr Pin FullPreCreate{
 "gml_Object_o_control_PreCreate_0",0x2018e70,0x2018af0,178,
 "652cf953487a00c6ee2f6486daa59102c988ad221bc27faab6cd9207fb20478c",
 "c8d1364ef9964f468dc89e646b00f2ad09fd01901abb87492cf0e34c2e4f4c5e"};
