#include "native-checkpoint-journals.hpp"
#include <Windows.h>
#include <bcrypt.h>
#include <fstream>
#include <iostream>
#include <map>

namespace r=stonks::clientreconcile;namespace j=stonks::clientjournal;
namespace stonks::clientreconcile::detail {extern void(*CopiedFileForCheck)(std::size_t,void*)noexcept;extern void* CopiedFileContext;}
struct Race {std::filesystem::path first;bool attempted=false,denied=false;};
void TryEarlierFile(std::size_t count,void* context)noexcept{if(count!=2)return;auto& race=*static_cast<Race*>(context);race.attempted=true;
    HANDLE writer=CreateFileW(race.first.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
    race.denied=writer==INVALID_HANDLE_VALUE;if(writer!=INVALID_HANDLE_VALUE)CloseHandle(writer);
}
unsigned checks=0;
void Check(bool yes){++checks;if(!yes)throw checks;}
void Write(const std::filesystem::path& file,std::string_view bytes){std::ofstream output(file,std::ios::binary);output.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));if(!output)throw 1;}
int wmain(int argc,wchar_t** argv){try{
    Check(argc==3);const std::filesystem::path fixtures(argv[1]),actual(argv[2]);
    Check(!std::filesystem::exists(fixtures));std::filesystem::create_directories(fixtures);
    const std::string valid="00000000000000000000000000000001-prepared.nwe";
    const auto folder=[&](const wchar_t* name){const auto path=fixtures/name;std::filesystem::create_directory(path);return path;};
    Check(r::CopyJournalInventory(L"relative").code==r::InventoryCode::InvalidRoot);
    Check(r::CopyJournalInventory(fixtures/L"missing").code==r::InventoryCode::InvalidRoot);
    const auto empty=folder(L"empty");auto result=r::CopyJournalInventory(empty);Check(result.code==r::InventoryCode::Copied&&result.files.empty()&&result.byteCount==0);
    const auto normal=folder(L"normal");Write(normal/valid,"immutable journal bytes");Write(normal/L"notes.txt","ignored local note");
    result=r::CopyJournalInventory(normal);Check(result.code==r::InventoryCode::Copied&&result.files.size()==1&&result.fingerprints.size()==1&&result.byteCount==23);
    Check(result.files[0].basename==valid&&result.files[0].bytes=="immutable journal bytes"&&result.fingerprints[0].byteCount==23);
    stonks::custody::Digest digest{};Check(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(result.files[0].bytes.data()),23,digest.data(),32)>=0);Check(digest==result.fingerprints[0].fingerprint);
    const auto badName=folder(L"bad-name");Write(badName/L"unexpected.nwe","x");result=r::CopyJournalInventory(badName);Check(result.code==r::InventoryCode::Capacity&&result.files.empty());
    const auto badPhase=folder(L"bad-phase");Write(badPhase/"00000000000000000000000000000001-unknown.nwe","x");Check(r::CopyJournalInventory(badPhase).code==r::InventoryCode::UnsafeFile);
    const auto badCase=folder(L"bad-case");Write(badCase/"00000000000000000000000000000001-prepared.NWE","x");Check(r::CopyJournalInventory(badCase).code==r::InventoryCode::UnsafeFile);
    const auto zero=folder(L"zero");Write(zero/valid,"");Check(r::CopyJournalInventory(zero).code==r::InventoryCode::Capacity);
    const auto large=folder(L"large");Write(large/valid,std::string(8193,'x'));Check(r::CopyJournalInventory(large).code==r::InventoryCode::Capacity);
    const auto subdir=folder(L"subdir");std::filesystem::create_directory(subdir/L"nested");Check(r::CopyJournalInventory(subdir).code==r::InventoryCode::UnsafeFile);
    const auto linked=folder(L"linked");const auto original=linked/L"source.bin";Write(original,"content");Check(CreateHardLinkW((linked/valid).c_str(),original.c_str(),nullptr));Check(r::CopyJournalInventory(linked).code==r::InventoryCode::UnsafeFile);
    const auto busy=folder(L"busy");Write(busy/valid,"content");HANDLE writer=CreateFileW((busy/valid).c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);Check(writer!=INVALID_HANDLE_VALUE);
    result=r::CopyJournalInventory(busy);CloseHandle(writer);Check(result.code==r::InventoryCode::UnsafeFile&&result.files.empty());
    const auto racing=folder(L"racing");Write(racing/valid,"first");Write(racing/"00000000000000000000000000000002-prepared.nwe","second");
    Race race{racing/valid};r::detail::CopiedFileContext=&race;r::detail::CopiedFileForCheck=TryEarlierFile;
    result=r::CopyJournalInventory(racing);r::detail::CopiedFileForCheck=nullptr;r::detail::CopiedFileContext=nullptr;
    Check(result.code==r::InventoryCode::Copied&&result.files.size()==2&&race.attempted&&race.denied);
    // Real production history is read independently; never changed by checks.
    result=r::CopyJournalInventory(actual);Check(result.code==r::InventoryCode::Copied&&result.files.size()==8&&result.fingerprints.size()==8);
    std::map<stonks::custody::Key,std::vector<j::Record>> chains;
    for(const auto& file:result.files){const auto record=j::Decode(file.basename,file.bytes);Check(record.has_value());chains[record->quote.id].push_back(*record);}
    Check(chains.size()==2);for(const auto& [id,records]:chains){(void)id;const auto chain=j::ValidateChain(records);Check(chain.code==j::Code::TerminalObserved&&chain.terminal.has_value());}
    std::cout<<checks<<" journal inventory checks PASS; actual8 immutable files /2 terminal trades read only\n";return 0;
}catch(unsigned n){std::cerr<<"FAIL check "<<n<<"\n";return 1;}catch(...){std::cerr<<"FAIL unavailable\n";return 1;}}
