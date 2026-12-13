#include "guest-creation.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace gc=stonks::guestcreation;
namespace db=stonks::ledger;
namespace {
unsigned checks=0;
void Check(bool yes,const char* description){if(!yes)throw std::runtime_error(description);++checks;std::cout<<"PASS "<<description<<'\n';}
gc::Key Id(unsigned char n){gc::Key value{};value[0]=n;return value;}
gc::Digest Hash(unsigned char n){gc::Digest value{};value[0]=n;return value;}
gc::Context Context(unsigned char player=2,std::uint64_t request=1){return {Id(1),Id(player),Id(3),request,0,0,7};}
gc::Catalog Catalog(){return {Id(3),7,{{0,gc::Profile::OrdinaryFinancialV1,Hash(10)},{9,gc::Profile::OrdinaryFinancialV1,Hash(11)}}};}
gc::Selection Selection(){return {"Guest One",0};}
void Model(){
    auto context=Context();auto catalog=Catalog();auto selection=Selection();gc::Code code;
    auto canonical=gc::CanonicalSelection(context,catalog,selection,&code);
    Check(canonical&&code==gc::Code::Prepared,"explicit catalog choice zero accepted without sentinel ambiguity");
    const auto decoded=gc::DecodeCanonical(*canonical);
    Check(decoded&&decoded->world==context.world&&decoded->configurationRevision==7&&decoded->choice.id==0&&
        decoded->choice.nativeProfileFingerprint==Hash(10)&&decoded->characterName==selection.characterName,"canonical selected name and native recipe decode exactly");
    Check(!gc::DecodeCanonical(canonical->substr(0,canonical->size()-1))&&!gc::DecodeCanonical(*canonical+"x"),"selection parser rejects truncated and trailing bytes");
    auto damaged=*canonical;damaged[0]='x';Check(!gc::DecodeCanonical(damaged),"selection parser rejects foreign schema domain");
    damaged=*canonical;damaged[std::string("STONKS-GUEST-SELECTION-v1").size()+16+8+4]=2;
    Check(!gc::DecodeCanonical(damaged),"unknown financial profile revision rejected");
    auto same=catalog;std::reverse(same.choices.begin(),same.choices.end());
    Check(gc::CanonicalSelection(context,same,selection)==canonical,"host catalog enumeration order does not change chosen request");
    auto c=context;c.requestId=2;
    Check(gc::CanonicalSelection(c,catalog,selection)==canonical,"semantic choice bytes independent from request delivery id");
    c.player=Id(8);Check(gc::CanonicalSelection(c,catalog,selection)==canonical,"player identity is authenticated ledger scope not wire selection bytes");
    c=context;c.configurationRevision=8;Check(!gc::CanonicalSelection(c,catalog,selection,&code)&&code==gc::Code::InvalidCatalog,"stale host configuration rejected");
    c=context;c.world=Id(4);Check(!gc::CanonicalSelection(c,catalog,selection),"foreign world catalog rejected");
    c=context;c.requestId=0;Check(!gc::CanonicalSelection(c,catalog,selection),"zero request rejected");
    c=context;c.session={};Check(!gc::CanonicalSelection(c,catalog,selection),"missing trusted session rejected");
    c=context;c.player={};Check(!gc::CanonicalSelection(c,catalog,selection),"missing authenticated identity rejected");
    c=context;c.previousIncarnation=db::MaxExactId;Check(!gc::CanonicalSelection(c,catalog,selection),"next incarnation overflow rejected");
    auto cat=catalog;cat.choices.clear();Check(!gc::CanonicalSelection(context,cat,selection),"absent native ordinary catalog rejected");
    cat=catalog;cat.choices[0].profile=gc::Profile::Unvalidated;Check(!gc::CanonicalSelection(context,cat,selection),"unvalidated native profile cannot authorize financial factory");
    cat=catalog;cat.choices[0].nativeProfileFingerprint={};Check(!gc::CanonicalSelection(context,cat,selection),"missing native provenance fingerprint rejected");
    cat=catalog;cat.choices.push_back(cat.choices[0]);Check(!gc::CanonicalSelection(context,cat,selection),"duplicate catalog identity rejected");
    cat=catalog;cat.choices[0].nativeProfileFingerprint=Hash(99);Check(gc::CanonicalSelection(context,cat,selection)!=canonical,"changed native recipe changes semantic request");
    auto s=selection;s.catalogChoice=3;Check(!gc::CanonicalSelection(context,catalog,s,&code)&&code==gc::Code::InvalidSelection,"guest cannot request an unapproved native profile");
    s=selection;s.characterName="Guest Two";Check(gc::CanonicalSelection(context,catalog,s)!=canonical,"changed exact selected name changes semantic request");
    s=selection;s.characterName="\xe5\xb1\xb1\xe7\x94\xb0";Check(gc::CanonicalSelection(context,catalog,s).has_value(),"bounded UTF8 character name preserved");
    for(const auto& bad:std::vector<std::string>{""," name","name ","a\nb",std::string("a\0b",3),std::string(65,'x'),"\xc0\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\xe2\x80\xa8"}){
        s=selection;s.characterName=bad;Check(!gc::CanonicalSelection(context,catalog,s),"malformed or bounded-name violation rejected");
    }
    Check(!gc::Result::tradingAuthorized&&!gc::Result::wholeActorReady&&!gc::Status::tradingAuthorized&&!gc::Status::wholeActorReady,"coordinator exposes no trading or whole actor readiness grant");
}
void Store(const std::filesystem::path& root){
    if(std::filesystem::exists(root))throw std::runtime_error("fixture directory must be fresh");
    std::filesystem::create_directories(root);db::ReceiptStore first(root/L"guest.sqlite3");
    Check(first.BeginSession(Id(1))==db::ResultCode::Committed,"fixture session initialized");
    for(unsigned char p:std::array<unsigned char,4>{2,4,5,6})Check(first.AddActor(Id(p),"{\"state\":\"uninitialized\"}")==db::ResultCode::Committed,"independent fixture actor reserved");
    Check(first.ConfigureOnboarding(Id(1),{Id(3),{1980,1,1},750000})==db::ResultCode::Committed,"host-owned starting cash policy configured");
    db::ReceiptStore second(root/L"guest.sqlite3");unsigned calls=0;
    const auto factory=[&](const gc::FactoryContext& f)->std::optional<gc::FinancialOpening>{
        ++calls;Check(f.openingCash==750000&&f.incarnation==f.authenticated.previousIncarnation+1&&f.choice.id==0,"factory receives ledger computed cash and host selected recipe");
        return gc::FinancialOpening{"{\"fixture\":true,\"incarnation\":"+std::to_string(f.incarnation)+",\"cash\":"+std::to_string(f.openingCash)+"}"};
    };
    Check(gc::ReadStatus(first,Id(1),Id(3),Id(2)).phase==gc::Phase::SelectionPending,"uninitialized authenticated guest starts in selection pending");
    const auto abandoned=first.RestoreGuestSlot(Id(2)),next=second.RestoreGuestSlot(Id(2));
    Check(abandoned.available&&next.available&&abandoned.salt&&next.salt&&abandoned.salt!=next.salt,"abandoned creation gets a fresh key on restart");
    const auto born=gc::Submit(first,Context(),Catalog(),Selection(),factory);
    const auto protectedSlot=second.RestoreGuestSlot(Id(2));
    Check(!protectedSlot.available&&protectedSlot.salt==next.salt,"created player keeps the same private slot after reopening");
    Check(born.code==gc::Code::Prepared&&born.receipt&&calls==1&&second.ReadCharacter(Id(2))->openingCash==750000,"cash grant private financial state and receipt commit together");
    Check(second.ReadCharacterSelection(Id(2),1)==gc::CanonicalSelection(Context(),Catalog(),Selection()),"canonical name and native profile persist in same grant transaction");
    const auto metadata=gc::ReadSelection(second,Id(1),Id(3),Id(2),1,7);
    Check(metadata&&metadata->characterName==Selection().characterName&&metadata->choice.nativeProfileFingerprint==Hash(10),"bootstrap reads actual immutable canonical name and recipe");
    Check(!gc::ReadSelection(second,Id(1),Id(3),Id(2),1,8)&&!gc::ReadSelection(second,Id(1),Id(3),Id(2),2,7),"bootstrap rejects foreign configuration or noncurrent incarnation selection");
    const auto before=*second.ReadActor(Id(2));const auto revision=second.WorldRevision();
    auto duplicate=gc::Submit(second,Context(),Catalog(),Selection(),{});
    Check(duplicate.code==gc::Code::Duplicate&&duplicate.receipt->bytes==born.receipt->bytes&&calls==1&&second.WorldRevision()==revision,"durable duplicate returns receipt even when factory no longer available");
    auto altered=Selection();altered.characterName="Another";
    Check(gc::Submit(second,Context(),Catalog(),altered,factory).code==gc::Code::Conflict&&calls==1,"same logical request cannot change character choice");
    Check(gc::Submit(first,Context(2,2),Catalog(),Selection(),factory).code==gc::Code::Conflict&&calls==1&&first.ReadActor(Id(2))->bytes==before.bytes,"new request cannot reset returning actor wealth");
    const auto status=gc::ReadStatus(second,Id(1),Id(3),Id(2));
    Check(status.phase==gc::Phase::FinancialPrepared&&status.incarnation==1&&status.actorRevision==1&&calls==1,"returning actor inspection never invokes factory or grants cash");
    Check(gc::ReadStatus(first,Id(1),Id(8),Id(2)).phase==gc::Phase::Unavailable,"foreign world cannot adopt actor financial state");
    auto other=gc::Submit(first,Context(4),Catalog(),Selection(),factory);
    Check(other.code==gc::Code::Prepared&&calls==2&&first.ReadCharacter(Id(4))->incarnation==1,"second authenticated actor coexists with same selection and world");
    const auto legacy=second.RestoreGuestSlot(Id(4));
    Check(!legacy.available&&!legacy.salt,"existing unsalted player keeps the original key");
    const auto world=first.WorldRevision();
    auto failed=gc::Submit(first,Context(5),Catalog(),Selection(),[](const auto&)->std::optional<gc::FinancialOpening>{return {};});
    Check(failed.code==gc::Code::FactoryUnavailable&&!first.ReadCharacter(Id(5))&&first.WorldRevision()==world&&first.ReadActor(Id(5))->revision==0,"unavailable native recipe rolls back grant and all revisions");
    Check(!first.ReadCharacterSelection(Id(5),1),"failed financial factory leaves no separately persisted selected identity");
    failed=gc::Submit(first,Context(5),Catalog(),Selection(),[](const auto&)->std::optional<gc::FinancialOpening>{return gc::FinancialOpening{std::string(2049,'x')};});
    Check(failed.code==gc::Code::InvalidFinancialOpening&&!first.ReadCharacter(Id(5))&&first.WorldRevision()==world,"oversized financial capability bytes roll back atomically");
    failed=gc::Submit(first,Context(5),Catalog(),Selection(),[](const auto&)->std::optional<gc::FinancialOpening>{throw std::runtime_error("codec fault");});
    Check(failed.code==gc::Code::StorageFailure&&!first.ReadCharacter(Id(5))&&first.WorldRevision()==world,"throwing pure codec leaves no character or grant");
    Check(gc::Submit(first,Context(5),Catalog(),Selection(),factory).code==gc::Code::Prepared,"exact rolled back request safely retries once factory available");
    const auto binary=gc::Submit(first,Context(6),Catalog(),Selection(),[](const auto&)->std::optional<gc::FinancialOpening>{return gc::FinancialOpening{std::string("TFIN1\0bytes",11)};});
    Check(binary.code==gc::Code::Prepared&&first.ReadActor(Id(6))->bytes==std::string("TFIN1\0bytes",11),"canonical financial binary bytes preserve embedded NUL without JSON coercion");
    db::Request retire{Id(1),Id(2),8,db::Fingerprint("fixture retirement")};
    Check(first.RetireCharacter(retire,1,1,"{\"estate\":\"fixture_disposed\"}").code==db::ResultCode::Committed&&gc::ReadStatus(first,Id(1),Id(3),Id(2)).phase==gc::Phase::Retired,"retirement is explicit not silently recreated on bootstrap");
    auto replacement=Context(2,9);replacement.previousIncarnation=1;replacement.expectedActorRevision=2;
    Check(gc::Submit(first,replacement,Catalog(),Selection(),factory).code==gc::Code::Prepared&&first.ReadCharacter(Id(2))->incarnation==2,"trusted retired lifecycle permits exactly next incarnation");
    Check(gc::Submit(second,Context(),Catalog(),Selection(),{}).code==gc::Code::Duplicate&&gc::ReadStatus(second,Id(1),Id(3),Id(2)).incarnation==2,"historical duplicate never rolls current replacement back");
    Check(!gc::ReadSelection(second,Id(1),Id(3),Id(2),1,7)&&gc::ReadSelection(second,Id(1),Id(3),Id(2),2,7).has_value(),"historical identity remains stored but cannot masquerade as current bootstrap");
    Check(first.BeginSession(Id(8))==db::ResultCode::Committed&&gc::Submit(first,Context(6,2),Catalog(),Selection(),factory).code==gc::Code::WrongSession,"expired authenticated transport session cannot create actor");
}
}
int wmain(int argc,wchar_t** argv){try{Model();if(argc==2)Store(std::filesystem::absolute(argv[1]));else if(argc!=1)throw std::runtime_error("optional fresh fixture directory only");std::cout<<checks<<" guest creation checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
