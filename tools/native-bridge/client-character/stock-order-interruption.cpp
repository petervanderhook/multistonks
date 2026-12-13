#include "stock-order-interruption.hpp"
#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <set>

namespace stonks::stockinterruption {
namespace {
void Need(bool value){if(!value)throw 1;}
template<class T>bool Nonzero(const T& value){return std::any_of(value.begin(),value.end(),[](auto b){return b!=0;});}
struct Handle {HANDLE value=INVALID_HANDLE_VALUE;explicit Handle(HANDLE h):value(h){}~Handle(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}Handle(const Handle&)=delete;Handle(Handle&& h)noexcept:value(h.value){h.value=INVALID_HANDLE_VALUE;}};
custody::Digest Hash(std::string_view bytes){Need(bytes.size()<=32768);custody::Digest hash{};Need(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),hash.data(),32)>=0);return hash;}
std::string Hex(const custody::Key& key){constexpr char digits[]="0123456789abcdef";std::string text;for(auto b:key){text+=digits[b>>4];text+=digits[b&15];}return text;}
custody::Key KeyFromHex(std::string_view text){Need(text.size()==32);custody::Key k{};auto digit=[](char c){Need((c>='0'&&c<='9')||(c>='a'&&c<='f'));return c<='9'?c-'0':c-'a'+10;};for(unsigned i=0;i<16;++i)k[i]=static_cast<unsigned char>(digit(text[2*i])*16+digit(text[2*i+1]));Need(Nonzero(k));return k;}
template<class T>void Blob(std::string& bytes,const T& value){bytes.append(reinterpret_cast<const char*>(value.data()),value.size());}
void Number(std::string& bytes,std::uint64_t value){for(unsigned i=0;i<8;++i)bytes+=static_cast<char>(value>>(i*8));}
custody::Digest QuoteHash(const custody::Quote& q){std::string b="NSTQ1";Blob(b,q.context.world);Blob(b,q.context.session);Blob(b,q.context.player);Blob(b,q.id);Blob(b,q.issuer);Blob(b,q.nativeInputFingerprint);for(auto n:{q.incarnation,q.generation,q.playerRevision,q.worldRevision,q.marketRevision,q.issuerRevision,q.quantity,q.gross,q.fee,q.issuedAtMs,q.expiresAtMs,static_cast<std::uint64_t>(q.side)})Number(b,n);return Hash(b);}
void Valid(const Anchor& a){Need(Nonzero(a.world)&&Nonzero(a.player)&&Nonzero(a.receipt)&&Nonzero(a.checkpoint)&&a.incarnation&&a.incarnation<=custody::Max);if(a.epoch)Need(Nonzero(a.epoch->first)&&Nonzero(a.epoch->second));}
std::string Link(const custody::Quote& q,const Anchor& a){Valid(a);Need(Nonzero(q.id)&&q.context.world==a.world&&q.context.player==a.player&&q.incarnation==a.incarnation);std::string b="NSTP1";Blob(b,a.world);Blob(b,a.player);Number(b,a.incarnation);Blob(b,QuoteHash(q));Blob(b,a.receipt);Blob(b,a.checkpoint);Blob(b,Hash(b));return b;}
bool SamePath(std::wstring_view a,std::wstring_view b){return a.size()==b.size()&&a.size()<2048&&CompareStringOrdinal(a.data(),static_cast<int>(a.size()),b.data(),static_cast<int>(b.size()),TRUE)==CSTR_EQUAL;}
bool Final(HANDLE h,const std::filesystem::path& path){std::array<wchar_t,2048> buffer{};const auto n=GetFinalPathNameByHandleW(h,buffer.data(),static_cast<DWORD>(buffer.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);if(!n||n>=buffer.size())return false;std::wstring_view actual(buffer.data(),n);if(actual.starts_with(L"\\\\?\\"))actual.remove_prefix(4);return SamePath(actual,path.native());}
std::vector<Handle> Pin(const std::filesystem::path& root){Need(root.is_absolute()&&root==root.lexically_normal()&&root.native().size()<240&&root.root_name().native().size()==2);std::vector<Handle> pins;auto current=root.root_path();auto pin=[&](){Handle h(CreateFileW(current.c_str(),FILE_LIST_DIRECTORY|FILE_TRAVERSE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));BY_HANDLE_FILE_INFORMATION info{};Need(h.value!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(h.value,&info)&&(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)&&Final(h.value,current));pins.push_back(std::move(h));};pin();for(const auto& part:root.relative_path()){Need(part!=L"."&&part!=L"..");current/=part;pin();}return pins;}
std::string Read(const std::filesystem::path& path){Handle h(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));BY_HANDLE_FILE_INFORMATION info{};Need(h.value!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(h.value,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&info.nNumberOfLinks==1&&info.nFileSizeHigh==0&&info.nFileSizeLow>0&&info.nFileSizeLow<=8192&&Final(h.value,path));std::string b(info.nFileSizeLow,0);DWORD n=0;Need(ReadFile(h.value,b.data(),static_cast<DWORD>(b.size()),&n,nullptr)&&n==b.size());return b;}
void Immutable(const std::filesystem::path& path,std::string_view bytes){if(std::filesystem::exists(path)){Need(Read(path)==bytes);return;}Handle h(CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_FLAG_WRITE_THROUGH|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));Need(h.value!=INVALID_HANDLE_VALUE);DWORD n=0;Need(WriteFile(h.value,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr)&&n==bytes.size()&&FlushFileBuffers(h.value));}
std::filesystem::path Archive(const std::filesystem::path& root,const std::filesystem::path& archive,const custody::Key& quote){const auto base=root.filename()==L"trade-state"?root:root.parent_path();Need(base.filename()==L"trade-state"&&archive==base.parent_path()/L"trade-cancelled");Need(Nonzero(quote));return archive/Hex(quote);}
clientjournal::Record Decode(const clientreconcile::JournalFile& file,const Anchor& a){if(file.bytes.starts_with("NCWE2")){const auto decoded=clientwallet::DecodeEpochJournal(file.basename,file.bytes);Need(decoded&&a.epoch&&decoded->epoch==a.epoch->first&&decoded->epochFingerprint==a.epoch->second);return decoded->record;}Need(!a.epoch);const auto decoded=clientjournal::Decode(file.basename,file.bytes);Need(decoded.has_value());return *decoded;}
std::filesystem::path ReplayRoot(const std::filesystem::path& root,const custody::Key& q){const auto base=root.filename()==L"trade-state"?root:root.parent_path();Need(base.filename()==L"trade-state"&&Nonzero(q));return base.parent_path()/L"trade-replay"/Hex(q);}
struct Cursor{std::string_view bytes;std::size_t at=0;std::string_view Take(std::size_t n){Need(at<=bytes.size()&&n<=bytes.size()-at);const auto out=bytes.substr(at,n);at+=n;return out;}std::uint64_t U(){const auto b=Take(8);std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(b[i]))<<(8*i);return n;}std::string Text(std::size_t max){const auto n=U();Need(n&&n<=max);return std::string(Take(static_cast<std::size_t>(n)));}};
struct ReplayManifest{custody::Receipt receipt;custody::Quote quote;std::vector<clientreconcile::JournalFile> originals;};
ReplayManifest ReadReplay(const std::filesystem::path& root,const custody::Key& id,const Anchor& anchor){
 const auto directory=ReplayRoot(root,id);const auto pinned=Pin(directory);const auto bytes=Read(root/(Hex(id)+".nrp"));Need(bytes.size()>32);
 const auto digest=Hash(std::string_view(bytes).substr(0,bytes.size()-32));Need(std::memcmp(digest.data(),bytes.data()+bytes.size()-32,32)==0);
 Cursor c{std::string_view(bytes).substr(0,bytes.size()-32)};Need(c.Take(5)=="NSRP1");const auto link=c.Take(157);const auto decision=c.Text(4096);const auto count=c.U();Need(count&&count<=8);ReplayManifest out;
 for(std::uint64_t i=0;i<count;++i){const auto name=c.Text(64);Need(name.starts_with(Hex(id)+"-")&&name.ends_with(".nwe"));const auto size=c.U();const auto hash=c.Take(32);const auto source=directory/L"original"/name;
  const bool stored=std::filesystem::exists(source),active=std::filesystem::exists(root/name);Need(stored||active);
  const auto data=Read(stored?source:root/name);Need(data.size()==size&&std::memcmp(Hash(data).data(),hash.data(),32)==0);out.originals.push_back({name,data});
 }
 Need(c.at==c.bytes.size());std::vector<clientjournal::Record> chain;
 for(const auto& file:out.originals){const auto record=Decode(file,anchor);if(chain.empty())out.quote=record.quote;Need(record.quote==out.quote&&record.quote.id==id);chain.push_back(record);}
 Need(std::any_of(chain.begin(),chain.end(),[](const auto& r){return r.phase==clientjournal::Phase::Prepared;})&&clientjournal::ValidateChain(chain).code!=clientjournal::Code::Conflict);
 Need(Link(out.quote,anchor)==link);const auto receipt=clientcustody::ReadReceipt(decision,out.quote);Need(receipt&&receipt->outcome==custody::Outcome::Accepted&&receipt->custodyCommitted);out.receipt=*receipt;return out;
}
bool SamePrivatePlan(const clientjournal::Record& r,const clientjournal::Record& plan){
 if(r.quote!=plan.quote||r.host!=plan.host||r.localCreation!=plan.localCreation||r.localRequest!=plan.localRequest||r.slot!=plan.slot||r.localFee!=plan.localFee||r.commissionBits!=plan.commissionBits)return false;
 if(r.phase==clientjournal::Phase::Prepared||r.phase==clientjournal::Phase::Reserved)return !r.receipt;
 if(!r.receipt||r.receipt->outcome!=custody::Outcome::Accepted||r.violationBits!=plan.violationBits)return false;
 std::vector<clientjournal::Write> financial;for(const auto& w:r.writes)if(!w.instance)financial.push_back(w);
 if(financial.size()!=plan.writes.size())return false;
 for(std::size_t i=0;i<financial.size();++i){const auto& a=financial[i];const auto& b=plan.writes[i];if(a.name!=b.name||a.before.array!=b.before.array||a.after!=b.after||a.before.backingLength!=b.before.backingLength||a.before.cell.bits!=b.before.cell.bits)return false;}return true;
}
clientjournal::Record AttemptRecord(const std::filesystem::path& root,const clientreconcile::JournalFile& f,const ReplayManifest& manifest,const Anchor& anchor){
 const auto original=std::find_if(manifest.originals.begin(),manifest.originals.end(),[&](const auto& o){return o.basename==f.basename&&o.bytes==f.bytes;});if(original!=manifest.originals.end())return Decode(f,anchor);
 const auto decoded=clientwallet::DecodeEpochJournal(f.basename,f.bytes);Need(decoded.has_value());const auto directory=ReplayRoot(root,manifest.quote.id)/("attempt-"+Hex(decoded->epoch));const auto pins=Pin(directory);
 const auto epoch=clientwallet::DecodeEpoch(Read(directory/L"epoch.nwa"));Need(epoch&&epoch->id==decoded->epoch&&epoch->fingerprint==decoded->epochFingerprint&&epoch->anchor.receipt==anchor.receipt&&epoch->anchor.recordFingerprint==anchor.checkpoint
  &&epoch->character.affinity.remoteWorld==anchor.world&&epoch->character.affinity.player==anchor.player&&epoch->character.affinity.incarnation==anchor.incarnation&&epoch->character.controller==static_cast<std::int64_t>(decoded->record.controller));return decoded->record;
}
}
Anchor Reference(const clientcheckpointstore::Record& record){const auto& o=record.observation;Anchor a{o.context.world,o.context.player,record.receiptId,record.fingerprint,o.context.incarnation,{}};if(o.frontier.epoch)a.epoch=std::pair{o.frontier.epoch->id,o.frontier.epoch->fingerprint};return a;}
bool WritePreflight(const std::filesystem::path& root,const custody::Quote& q,const Anchor& anchor)noexcept{try{const auto pins=Pin(root);Immutable(root/(Hex(q.id)+".nsp"),Link(q,anchor));return true;}catch(...){return false;}}
bool WriteAcceptance(const std::filesystem::path& root,const custody::Quote& q,const Anchor& anchor,std::string_view raw)noexcept{try{
 const auto decoded=clientjournal::DecodeAcceptance(raw);Need(decoded&&decoded->quote==q&&raw.size()<=4096);
 for(const auto& w:decoded->writes)Need(!w.instance);
 const auto pins=Pin(root);const auto link=Link(q,anchor);Need(Read(root/(Hex(q.id)+".nsp"))==link);
 std::string bytes="NSAP1";bytes+=link;Number(bytes,raw.size());bytes+=raw;Blob(bytes,Hash(bytes));
 Immutable(root/(Hex(q.id)+".nsa"),bytes);return true;
 }catch(...){return false;}}
std::optional<clientjournal::Record> ReadAcceptance(const std::filesystem::path& root,const custody::Quote& q,const Anchor& anchor)noexcept{try{
 const auto pins=Pin(root);const auto bytes=Read(root/(Hex(q.id)+".nsa"));const auto link=Link(q,anchor);
 Need(bytes.size()>=5+link.size()+8+32&&bytes.starts_with("NSAP1")&&bytes.substr(5,link.size())==link);
 const auto offset=5+link.size();std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[offset+i]))<<(8*i);
 Need(n&&n<=4096&&offset+8+n+32==bytes.size());const auto digest=Hash(std::string_view(bytes).substr(0,bytes.size()-32));
 Need(std::memcmp(digest.data(),bytes.data()+bytes.size()-32,32)==0&&Read(root/(Hex(q.id)+".nsp"))==link);
 auto record=clientjournal::DecodeAcceptance(std::string_view(bytes).substr(offset+8,static_cast<std::size_t>(n)));Need(record&&record->quote==q);
 for(const auto& w:record->writes)Need(!w.instance);return record;
 }catch(...){return {};}}
Plan Inspect(const std::filesystem::path& root,const std::filesystem::path& archive,const Anchor& anchor,const clientreconcile::JournalInventory& inventory,std::span<const clientwallet::CoveredJournal> covered)noexcept{Plan result;try{
 Valid(anchor);const auto pins=Pin(root);Need(inventory.code==clientreconcile::InventoryCode::Copied&&inventory.files.size()==inventory.fingerprints.size());
 std::map<std::string,clientwallet::CoveredJournal,std::less<>> expected;for(const auto& f:covered)Need(expected.emplace(f.basename,f).second);
 std::set<std::string> present;for(std::size_t i=0;i<inventory.files.size();++i){const auto& file=inventory.files[i];const auto found=std::find_if(inventory.fingerprints.begin(),inventory.fingerprints.end(),[&](const auto& f){return f.basename==file.basename;});Need(found!=inventory.fingerprints.end()&&found->byteCount==file.bytes.size()&&found->fingerprint==Hash(file.bytes));const auto known=expected.find(file.basename);if(known!=expected.end()){Need(known->second==*found&&present.insert(file.basename).second);}else{Need(result.remaining.size()<8);result.remaining.push_back(file);}}
 Need(present.size()==expected.size());std::optional<ReplayManifest> replay;unsigned tickets=0;
 for(const auto& entry:std::filesystem::directory_iterator(root))if(entry.path().extension()==L".nrp"){
  Need(++tickets<=64);const auto stem=entry.path().stem().string();const auto id=KeyFromHex(stem);
  if(std::any_of(covered.begin(),covered.end(),[&](const auto& j){return j.basename.starts_with(stem+"-");}))continue;
  Need(!replay);replay=ReadReplay(root,id,anchor);
 }
 if(replay){const auto acceptance=ReadAcceptance(root,replay->quote,anchor);Need(acceptance.has_value());
  for(const auto& file:result.remaining){Need(file.basename.starts_with(Hex(replay->quote.id)+"-"));const auto r=AttemptRecord(root,file,*replay,anchor);Need(SamePrivatePlan(r,*acceptance));}
  result.quote=replay->quote;result.anchor=anchor;result.code=Code::Replay;return result;}
 if(result.remaining.empty()){result.code=Code::NoPending;return result;}
 result.anchor=anchor;std::vector<clientjournal::Record> records;std::set<std::string> names;
 for(const auto& file:result.remaining){auto decoded=Decode(file,anchor);if(records.empty())result.quote=decoded.quote;Need(decoded.quote==result.quote&&names.insert(file.basename).second);records.push_back(std::move(decoded));}
 const auto link=Read(root/(Hex(result.quote.id)+".nsp"));Need(link==Link(result.quote,anchor));
 const auto archived=Archive(root,archive,result.quote.id);
 if(std::filesystem::exists(archived)){const auto archivePins=Pin(archived);for(const auto* phase:{"prepared","reserved"}){const auto name=Hex(result.quote.id)+"-"+phase+".nwe";if(names.contains(name))continue;const auto path=archived/name;if(std::filesystem::exists(path)){auto record=Decode({name,Read(path)},anchor);Need(record.quote==result.quote);records.push_back(std::move(record));}}}
 Need(records.size()<=8&&std::any_of(records.begin(),records.end(),[](const auto& r){return r.phase==clientjournal::Phase::Prepared;}));
 Need(clientjournal::ValidateChain(records).code!=clientjournal::Code::Conflict);
 const bool preparing=std::all_of(records.begin(),records.end(),[](const auto& r){return r.phase==clientjournal::Phase::Prepared||r.phase==clientjournal::Phase::Reserved;});
 if(!preparing)Need(ReadAcceptance(root,result.quote,anchor).has_value());
 result.code=preparing?Code::Prepared:Code::Resolution;return result;
 }catch(...){result.code=Code::Conflict;return result;}}
bool ArchiveCancelled(const std::filesystem::path& root,const std::filesystem::path& archive,const Plan& plan,const custody::Receipt& receipt)noexcept{try{
 Need(plan.code==Code::Prepared&&receipt.outcome==custody::Outcome::Cancelled&&!receipt.custodyCommitted);
 const auto wire=custody::ReceiptJson(receipt);Need(wire&&clientcustody::ReadReceipt(*wire,plan.quote)==receipt);
 const auto pins=Pin(root);Need(Read(root/(Hex(plan.quote.id)+".nsp"))==Link(plan.quote,plan.anchor));
 const auto destination=Archive(root,archive,plan.quote.id);const auto parentPins=Pin(archive.parent_path());std::filesystem::create_directory(archive);const auto archivePins=Pin(archive);std::filesystem::create_directory(destination);const auto destinationPins=Pin(destination);
 Immutable(destination/L"decision.json",*wire);
 for(const auto& file:plan.remaining){Need(file.basename==Hex(plan.quote.id)+"-prepared.nwe"||file.basename==Hex(plan.quote.id)+"-reserved.nwe");const auto from=root/file.basename,to=destination/file.basename;Need(Read(from)==file.bytes&&!std::filesystem::exists(to));Need(MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH));}
 return true;
 }catch(...){return false;}}
bool RetainAccepted(const std::filesystem::path& root,const Plan& plan,const custody::Receipt& receipt)noexcept{try{
 Need(plan.code==Code::Prepared||plan.code==Code::Resolution||plan.code==Code::Replay);
 const auto wire=custody::ReceiptJson(receipt);Need(wire&&clientcustody::ReadReceipt(*wire,plan.quote)==receipt&&receipt.outcome==custody::Outcome::Accepted&&receipt.custodyCommitted);
 const auto pins=Pin(root);const auto acceptance=ReadAcceptance(root,plan.quote,plan.anchor);Need(acceptance.has_value());
 const auto directory=ReplayRoot(root,plan.quote.id);const auto parentPins=Pin(directory.parent_path().parent_path());std::filesystem::create_directory(directory.parent_path());const auto archivePins=Pin(directory.parent_path());std::filesystem::create_directory(directory);const auto directoryPins=Pin(directory);std::filesystem::create_directory(directory/L"original");const auto originalsPins=Pin(directory/L"original");
 const auto ticket=root/(Hex(plan.quote.id)+".nrp");
 if(!std::filesystem::exists(ticket)){
  Need(plan.code!=Code::Replay&&!plan.remaining.empty()&&plan.remaining.size()<=8);std::string bytes="NSRP1";bytes+=Link(plan.quote,plan.anchor);Number(bytes,wire->size());bytes+=*wire;Number(bytes,plan.remaining.size());
  for(const auto& file:plan.remaining){const auto r=Decode(file,plan.anchor);Need(SamePrivatePlan(r,*acceptance));
   if(r.receipt)Need(r.receipt->id==receipt.id&&r.receipt->outcome==receipt.outcome&&r.receipt->playerQuantity==receipt.playerQuantity&&r.receipt->playerRevision==receipt.playerRevision&&r.receipt->worldRevision==receipt.worldRevision&&r.receipt->marketRevision==receipt.marketRevision&&r.receipt->issuerRevision==receipt.issuerRevision);
   Need(Read(root/file.basename)==file.bytes);Number(bytes,file.basename.size());bytes+=file.basename;Number(bytes,file.bytes.size());Blob(bytes,Hash(file.bytes));
  }
  Blob(bytes,Hash(bytes));Immutable(directory/L"decision.json",*wire);Immutable(directory/L"source.nsp",Link(plan.quote,plan.anchor));Immutable(directory/L"acceptance.nsa",Read(root/(Hex(plan.quote.id)+".nsa")));Immutable(ticket,bytes);
 }
 const auto manifest=ReadReplay(root,plan.quote.id,plan.anchor);Need(manifest.quote==plan.quote&&manifest.receipt==receipt);
 for(const auto& file:plan.remaining){Need(Read(root/file.basename)==file.bytes);const auto record=AttemptRecord(root,file,manifest,plan.anchor);Need(SamePrivatePlan(record,*acceptance));
  const auto original=std::find_if(manifest.originals.begin(),manifest.originals.end(),[&](const auto& f){return f.basename==file.basename&&f.bytes==file.bytes;});std::filesystem::path target;
  if(original!=manifest.originals.end())target=directory/L"original"/file.basename;
  else{const auto decoded=clientwallet::DecodeEpochJournal(file.basename,file.bytes);Need(decoded.has_value());target=directory/("attempt-"+Hex(decoded->epoch))/file.basename;}
   // Resuming the same parent can reuse its sealed epoch. Preserve every
   // repeated crash's phase file as well; never overwrite earlier evidence.
   // The same epoch/name must still have exactly the same immutable bytes.
   if(std::filesystem::exists(target)){
    Need(Read(target)==file.bytes);const auto first=target;unsigned copy=0;
    do{Need(++copy<=64);target=first.parent_path()/("repeat-"+std::to_string(copy)+"-"+file.basename);
     if(std::filesystem::exists(target))Need(Read(target)==file.bytes);
    }while(std::filesystem::exists(target));
   }
   Need(MoveFileExW((root/file.basename).c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH));
 }
 return true;
 }catch(...){return false;}}
std::optional<clientjournal::Record> OriginalPrepared(const std::filesystem::path& root,const Plan& plan)noexcept{try{
 const auto pins=Pin(root);const auto manifest=ReadReplay(root,plan.quote.id,plan.anchor);Need(manifest.quote==plan.quote);
 const auto name=Hex(plan.quote.id)+"-prepared.nwe";const auto found=std::find_if(manifest.originals.begin(),manifest.originals.end(),[&](const auto& f){return f.basename==name;});Need(found!=manifest.originals.end());return Decode(*found,plan.anchor);
 }catch(...){return {};}}
bool BeginReplayAttempt(const std::filesystem::path& root,const Plan& plan,const clientwallet::ResumeEpoch& attempt)noexcept{try{
 const auto pins=Pin(root);const auto manifest=ReadReplay(root,plan.quote.id,plan.anchor);Need(manifest.quote==plan.quote);const auto& e=attempt.Data();
 Need(e.anchor.receipt==plan.anchor.receipt&&e.anchor.recordFingerprint==plan.anchor.checkpoint&&e.character.affinity.remoteWorld==plan.anchor.world&&e.character.affinity.player==plan.anchor.player&&e.character.affinity.incarnation==plan.anchor.incarnation);
 const auto bytes=clientwallet::EncodeEpoch(e);Need(bytes&&bytes->size()<=8192);const auto directory=ReplayRoot(root,plan.quote.id);const auto parentPins=Pin(directory);const auto target=directory/("attempt-"+Hex(e.id));std::filesystem::create_directory(target);const auto targetPins=Pin(target);Immutable(target/L"epoch.nwa",*bytes);return true;
 }catch(...){return false;}}
}
