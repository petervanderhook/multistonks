// Separate complete source bodies: the two editions have different lengths.
// Disposable full-constructor observation only; no production factory grant.
constexpr Pin FullCreateGog{
 "gml_Object_o_control_Create_0",0x1bc75c0,0x1bc75c0,135160,
 "66ab6e67c10b549e904fef3840de24902f9c94a06e5adfb8628449ed1a4ff9b3",
 "66ab6e67c10b549e904fef3840de24902f9c94a06e5adfb8628449ed1a4ff9b3"};
constexpr Pin FullCreateSteam{
 "gml_Object_o_control_Create_0",0x1bfa6e0,0x1bfa6e0,135288,
 "11f2f43db738356b530ac629ea92fc0dd96752d2e9dd59c0ec1688f2045a37db",
 "11f2f43db738356b530ac629ea92fc0dd96752d2e9dd59c0ec1688f2045a37db"};

// Exact internal metadata field installation from the native Global bootstrap.
// Bootstrap is a 61-byte source prefix, not a claimed complete function.
constexpr Pin FullCreateObjectBootstrapPins[]{
 {"object_add",0x22b7680,0x22e7d90,145,"ab168424d1cb713724a13bf9972f2e094cbc76fe3c8a711f5c6e849a91d99dd1","9a6275da8989c3c7ca1a08eae94fc9083557b0381271d6c7bcc11045b0b9da9b"},
 {"object_container_bootstrap",0x22f16a1,0x2321db1,61,"1ef59890620c922a418e1e4eaa646072fa24395ca9ba367f687c0a2dc949ca71","114e2fc463f68c891043de546a8924b2f5ff7e7f9ffed404c59a27b21c41cd4d"},
};
// Layout/correspondence anchors for the read-only cold ScriptRef census.
constexpr Pin ColdObjectPins[]{
 {"compiled_script_ref_create",0x22d85e0,0x2308cf0,220,"eba5d578ffad26f63fa6fbeba65588142c411bb7e988190f52fcd698b1a13990","c7e6f0d30c0e00919b84b653ed52001f36c1525fb36de42ad712a7138a8ca416"},
 {"static_from_script_index",0x22d7ae0,0x23081f0,513,"bc711990a17353373274b48bc1cf1f9c70a9edbb21a7a9aed133ad01c56aa737","31acdddafadf319b23e2df68c0a5197e9d88f929f3a62b056eeb690818a37705"},
};

// Native lifecycle initialization precedes the main Create body.
constexpr Pin FullPreCreate{
 "gml_Object_o_control_PreCreate_0",0x1f75310,0x1fa7cf0,178,
 "a8c004a77a0a176a0fe1ac115c4fd8541121125d9b5125502a640006444f4675",
 "c34959aaeb3f186cff4ccd215680b483895e69e076a1e489b2084aa0f7a8dd2f"};
