// Runtime-free fixture: exact production NCWE1 writer and resumed binding /
// Complete bodies. Native ownership and pinned game PE are explicit stubs;
// all journal Windows file checks, hashing, codec and Store remain actual.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),out=path.join(root,'build/wallet-epoch');fs.mkdirSync(out,{recursive:true});
const source=fs.readFileSync(path.join(__dirname,'native-client-trade-wallet.cpp'),'utf8');
function fn(marker){const start=source.indexOf(marker);assert(start>=0,marker);const brace=source.indexOf('{',start);let n=1,i=brace+1,quote='',comment='';for(;n&&i<source.length;++i){const c=source[i],next=source[i+1];if(comment==='line'){if(c==='\n')comment='';continue;}if(comment==='block'){if(c==='*'&&next==='/'){comment='';i++;}continue;}if(quote){if(c==='\\'){i++;continue;}if(c===quote)quote='';continue;}if(c==='/'&&next==='/'){comment='line';i++;continue;}if(c==='/'&&next==='*'){comment='block';i++;continue;}if(c==='"'||c==="'"){quote=c;continue;}if(c==='{')n++;if(c==='}')n--;}assert.equal(n,0);return source.slice(start,i);}
const writerStart=source.indexOf('std::string b="NCWE1"'),writerEnd=source.indexOf('Need(b.size()<=8192,Code::StorageFailure);',writerStart);assert(writerEnd>writerStart);
const writer=source.slice(writerStart,writerEnd)+'Need(b.size()<=8192,Code::StorageFailure);return b;';
const complete=fn('void Complete('),bind=fn('bool NativeClientTradeWallet::BindResumed(').replace('NativeClientTradeWallet::','FixtureWallet::');
assert(bind.includes('actual==epoch.Journals()'));assert(bind.includes('s.Same()'));assert(bind.includes('s.recovery=true'));assert(complete.includes('EpochStep('));
const header=String.raw`#pragma once
namespace stonks::clientwallet::epochfixture {
// Fake numeric DATA cells only. No native setters/originals are invoked.
struct Cell {unsigned m_Kind=0;double value=0;std::vector<Cell> cells;Cell()=default;Cell(double n,unsigned kind=0):m_Kind(kind),value(n){}std::int64_t ToInt64()const{return static_cast<std::int64_t>(value);}};
inline double Number(const Cell& c){return c.value;}inline std::uint64_t Count(const Cell& c){return static_cast<std::uint64_t>(c.value);}
struct Plan {const char* name;Cell before,after;std::optional<Cell> instance;};
struct WriterFixture {
 clientcharacter::LocalCharacter character;unsigned slot=0;std::uint64_t fee=0;double commission=.99;std::optional<double> violation;
 std::size_t Size(Cell& c){return c.cells.size();}Cell* At(Cell& c,std::size_t i){return &c.cells.at(i);}Cell Member(const Cell& c,const char*){return c;}
 std::string Encode(const custody::Quote& q,const std::vector<Plan>& writes,const custody::Receipt* receipt=nullptr){`+writer+String.raw`}
};
// These are the ONLY native-only substitutions used by actual BindResumed.
inline bool Pins(bool){return true;}
struct State {
 void* engine=reinterpret_cast<void*>(1);bool steam=false,bound=false,running=false,recovery=false,frontierAvailable=false;DWORD thread=0;
 clientcharacter::LocalCharacter character;Callbacks callbacks;std::filesystem::path journalBase;std::vector<Handle> pins;std::optional<EpochData> epoch;std::vector<custody::Key> coveredQuotes;custody::Digest frontierFingerprint{};
 std::vector<Terminal> completed;std::vector<CompletedTrade> completedTrades;std::vector<clientjournal::Record> activeRecords;std::vector<JournalEvidence> activeEvidence;std::optional<custody::Quote> pending;std::uint64_t fee=0;unsigned sameCalls=0;
 void Same(){++sameCalls;Need(callbacks.currentCharacter&&SameCharacter(*callbacks.currentCharacter(),character),Code::WrongBinding);}
 `+complete+String.raw`
};
class FixtureWallet {public:std::unique_ptr<State> impl_=std::make_unique<State>();bool BindResumed(DWORD,const clientcharacter::LocalCharacter&,const ResumeEpoch&)noexcept;};
`+bind+String.raw`
inline Cell Array(double n){Cell c;c.m_Kind=2;c.cells.resize(30);c.cells[0].value=n;return c;}
}
`;
fs.writeFileSync(path.join(out,'actual-wallet-epoch-fixture.hpp'),header);console.log('Extracted exact production NCWE1 writer / BindResumed / Complete; native-only stubs explicit');
// Captured from the previously successful73-check synthetic NCWA2 fixture.
// Only its synthetic path was normalized to C:\checkpoint-fixture\journals.
// This frozen old byte layout independently guards revision preservation.
const legacyEpochHex='4e4357413278e1f27ecb547b78ce63509e2a42de6c32423155fad43ebf08b748b12af3bbecbbeba14648d5262a4852e0672a2bd17b0657a753449be72e14b882ff2b185870608fe4c732c03f6a3b3a232e9bdf2024e9a77843e4903659ab89b790273bdea40f86e452819ec98a8887b959e58e23948ad9c16b6fa9ab650ac30613e4dbf74f0a0000000000000073617665736c6f745f3406000000000000006d616e75616c180000000000000073617665736c6f745f342f6d616e75616c5f312e736176650100000000000000010000000000000002000000000000000200000000000000000000000000000002000000000000000000000000000000010000000000000000000000000000000300000000000000000000000000000004000000000000000000000000000000010000000000000001000000000000000100000000000000020000000000000004000000000000000200000000000000060000000000000000000000000000000300000000000000000000000000000007000000000000000a0000000000000073617665736c6f745f34070000000000000066697874757265070000000000000066697874757265010000000000000002000000000000000c00000000000000000000000000000000000000000000000400000000000000333333333333e33f0000000060e32641000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000500000000000000000000000000000002000000000000000100000000000000c8010000000000000100000000000000010000000000000000000000000000000000000000000000010000000000000008000000000000004527a8cf71d979d8c12ff1dce068180d97dad0e5f92be51a1015ee9e63141e481e00000000000000433a5c636865636b706f696e742d666978747572655c6a6f75726e616c730100000000000000010000000000000000000000000000000000000000000000';
fs.appendFileSync(path.join(out,'actual-wallet-epoch-fixture.hpp'),'\nnamespace stonks::clientwallet::epochfixture {inline std::string LegacyEpochBytes(){const std::string hex="'+legacyEpochHex+'";std::string bytes;auto nibble=[](char c){return c<=\'9\'?c-\'0\':c-\'a\'+10;};for(std::size_t i=0;i<hex.size();i+=2)bytes+=static_cast<char>(nibble(hex[i])*16+nibble(hex[i+1]));return bytes;}}\n');
