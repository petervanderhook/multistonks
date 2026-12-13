#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
namespace fs=std::filesystem;
using BuildProbe=int(*)(const wchar_t*);
using JsonProbe=int(*)(const char*,unsigned);
namespace {
unsigned checks=0;
void Check(bool yes,const char* text){if(!yes)throw std::runtime_error(text);++checks;std::cout<<"PASS "<<text<<'\n';}
void ByteChange(const fs::path& path,std::uint64_t offset){std::fstream f(path,std::ios::in|std::ios::out|std::ios::binary);f.seekg(offset);char b=0;if(!f.read(&b,1))throw std::runtime_error("fixture read");b^=1;f.seekp(offset);if(!f.write(&b,1))throw std::runtime_error("fixture write");}
std::uint64_t TextOffset(const fs::path& exe){std::ifstream f(exe,std::ios::binary);IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    f.read(reinterpret_cast<char*>(&dos),sizeof(dos));f.seekg(dos.e_lfanew);f.read(reinterpret_cast<char*>(&nt),sizeof(nt));
    if(!f||dos.e_magic!=IMAGE_DOS_SIGNATURE||nt.Signature!=IMAGE_NT_SIGNATURE)throw std::runtime_error("fixture PE");
    f.seekg(static_cast<std::uint64_t>(dos.e_lfanew)+4+sizeof(IMAGE_FILE_HEADER)+nt.FileHeader.SizeOfOptionalHeader);
    for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i){IMAGE_SECTION_HEADER s{};f.read(reinterpret_cast<char*>(&s),sizeof(s));if(!f)throw std::runtime_error("fixture section");if(!memcmp(s.Name,".text\0\0\0",8))return s.PointerToRawData;}
    throw std::runtime_error("fixture .text absent");
}
}
int wmain(int argc,wchar_t** argv){HMODULE module=nullptr;try{
    if(argc!=5)throw std::runtime_error("DLL,Steam exe,GOG exe,new fixture root required");
    const auto dll=fs::absolute(argv[1]),steam=fs::absolute(argv[2]),gog=fs::absolute(argv[3]),root=fs::absolute(argv[4]);
    if(fs::exists(root)||root==root.root_path()||root==steam.parent_path()||root==gog.parent_path())throw std::runtime_error("fresh isolated fixture root required");
    fs::create_directories(root);
    module=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!module)throw std::runtime_error("compiled probe DLL failed to load");
    auto build=reinterpret_cast<BuildProbe>(GetProcAddress(module,"stonks_mp_probe_build"));
    auto json=reinterpret_cast<JsonProbe>(GetProcAddress(module,"stonks_mp_probe_json_bounds"));
    if(!build||!json)throw std::runtime_error("compiled probe export missing");
    std::wcout<<L"Steam fingerprint input: "<<steam.native()<<L'\n'
              <<L"GOG fingerprint input: "<<gog.native()<<L'\n';
    Check(build(steam.c_str())==1,"supplied Steam fingerprint accepted");
    Check(build(gog.c_str())==2,"supplied GOG fingerprint accepted");
    const auto fixture=root/L"STONKS-9800.exe",data=root/L"data.win";
    fs::copy_file(gog,fixture);fs::copy_file(gog.parent_path()/L"data.win",data);
    Check(build(fixture.c_str())==2,"isolated GOG copy accepted");
    fs::copy_file(steam,fixture,fs::copy_options::overwrite_existing);
    Check(build(fixture.c_str())==0,"mixed edition executable/data rejected");
    fs::copy_file(steam.parent_path()/L"data.win",data,fs::copy_options::overwrite_existing);
    ByteChange(fixture,TextOffset(fixture));Check(build(fixture.c_str())==0,"changed native code rejected");
    fs::copy_file(steam,fixture,fs::copy_options::overwrite_existing);ByteChange(data,0);
    Check(build(fixture.c_str())==0,"changed game data rejected");
    Check(build((root/L"missing.exe").c_str())==0,"missing executable rejected");
    auto bound=[&](const std::string& s){return json(s.data(),static_cast<unsigned>(s.size()));};
    Check(bound("{\"revision\":1,\"companies\":[{\"id\":\"one\",\"price\":10}]}")==1,"bounded market JSON accepted");
    Check(bound("{\"text\":\"a\\\"{b}\\\\\"}")==1,"escaped JSON string accepted");
    Check(bound("{\"x\":[[[[[[[[[0]]]]]]]]]}")==0,"deep JSON containers rejected");
    Check(bound("{\"x\":\""+std::string(4097,'x')+"\"}")==0,"oversized JSON string rejected");
    Check(bound("{\"x\":1e999}")==0,"overflowing JSON number rejected");
    Check(bound("{\"x\":\""+std::string(65536,'x')+"\"}")==0,"oversized JSON body rejected");
    Check(bound("{\"x\":\"bad\ntext\"}")==0,"raw JSON string control rejected");
    FreeLibrary(module);std::cout<<checks<<" compiled build/JSON guard checks passed\n";return 0;
}catch(const std::exception& e){if(module)FreeLibrary(module);std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
