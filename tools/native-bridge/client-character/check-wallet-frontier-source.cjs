const fs=require('fs'),path=require('path'),assert=require('assert/strict');
const source=fs.readFileSync(path.join(__dirname,'native-client-trade-wallet.cpp'),'utf8'),out=path.join(__dirname,'build/trade-wallet');fs.mkdirSync(out,{recursive:true});
const begin=source.indexOf('std::optional<CompletedFrontier> NativeClientTradeWallet::CompletedForCheckpoint()'),end=source.indexOf('bool NativeClientTradeWallet::BlocksNativeTrading()',begin);assert(begin>=0&&end>begin);
const getter=source.slice(begin,end).replace('NativeClientTradeWallet::CompletedForCheckpoint','FrontierFixture::CompletedForCheckpoint');
const reserve=source.slice(source.indexOf('Result NativeClientTradeWallet::Reserve('),source.indexOf('Result NativeClientTradeWallet::Resolve('));assert(reserve.indexOf('s.frontierAvailable=false')>=0&&reserve.indexOf('s.frontierAvailable=false')<reserve.indexOf('s.Journal('));
assert(reserve.indexOf('if(s.pending)')<reserve.indexOf('s.NewReservationAvailable(q,newsOffer)'));
assert(reserve.indexOf('for(const auto& done:s.completed)')<reserve.indexOf('s.NewReservationAvailable(q,newsOffer)'));
assert(reserve.indexOf('s.NewReservationAvailable(q,newsOffer)')<reserve.indexOf('s.frontierAvailable=false'));
assert(reserve.indexOf('s.activeRecords.clear()')>reserve.indexOf('s.NewReservationAvailable(q,newsOffer)'));
const availability=source.slice(source.indexOf(' void NewReservationAvailable('),source.indexOf(' std::size_t Size('));
assert(availability.indexOf('if(newsOffer)')>availability.indexOf('date_get_weekday'));
assert(availability.indexOf('if(newsOffer)')<availability.indexOf('reserve_market_closed'));
assert(availability.includes('q.side==custody::Side::Buy&&Number(Global("insader_zaborona"))!=1'));
assert(reserve.includes('s.AcceptedWrites(q,newsOffer)'));
for(const text of ['callbacks.currentWorld()','WorldForQuote(*frame,q,character)','date==frame->clock.nativeDateTime','date_get_weekday','NativeWorkUnavailable(Global("parttimework_days"),frame->clock.weekday)','Number(Global("insader_zaborona"))!=1'])assert(availability.includes(text),text);
assert(availability.includes('NativeExchangeCutoff(Member(*exchange,"timeout"),Global("diff_limits"),Member(self,"timer"))'));
assert(availability.includes('exchangeId.ToInt64()>=0&&exchangeId.ToInt64()<=INT32_MAX'));
assert(!availability.includes('holyday')&&!availability.includes('Set(')&&!availability.includes('Journal('));
const ui=fs.readFileSync(path.join(__dirname,'native-client-trades.cpp'),'utf8');
const input=ui.slice(ui.indexOf('    void InputUi()'),ui.indexOf('    void ObserveUi('));
assert(input.includes('work.has_value()&&ban.has_value()'));assert(input.includes('frame->clock.marketClosed||*work||*ban'));assert(input.includes('stonks_mp_guest_stock_ui_closed_reason'));
assert(input.includes('cutoff.has_value()')&&input.includes('||*cutoff'));
const start=ui.slice(ui.indexOf('    bool StartOrder('),ui.indexOf('    void InputUi()'));assert(start.indexOf('WorkUnavailable(*frame)')<start.indexOf('order=Order'));assert(start.indexOf('TradingBan()')<start.indexOf('order=Order'));
assert(start.indexOf('ExchangeCutoff(*frame)')<start.indexOf('order=Order'));
const journal=source.slice(source.indexOf(' void Journal('),source.indexOf(' void Apply('));assert(journal.indexOf('activeEvidence.push_back')>journal.indexOf('read==b'));assert(journal.includes('FlushFileBuffers')&&journal.includes('state.recovery=true;state.frontierAvailable=false;'));
const guardAt=journal.indexOf('struct JournalWrite{'),guardEnd=journal.indexOf('attempt{*this};',guardAt);assert(guardAt>=0&&guardEnd>guardAt);const ioGuard=journal.slice(guardAt,guardEnd+'attempt{*this};'.length);
const resolve=source.slice(source.indexOf('Result NativeClientTradeWallet::Resolve('),begin);assert(resolve.indexOf('s.Complete(')>resolve.indexOf('accepted?"applied":"refunded",writes,&receipt'));
assert(!resolve.includes('NewReservationAvailable')&&!resolve.includes('currentWorld')&&!resolve.includes('parttimework_days')&&!resolve.includes('marketClosed'));
assert(!resolve.includes('ExchangeCutoff')&&!resolve.includes('diff_limits'));
const complete=source.slice(source.indexOf(' void Complete('),source.indexOf(' Result Status('));assert(complete.indexOf('ValidateChain')<complete.indexOf('completed.push_back'));assert(complete.indexOf('frontierAvailable=true')>complete.indexOf('completedTrades.push_back'));assert(!getter.includes('Set(')&&!getter.includes('Journal('));
fs.writeFileSync(path.join(out,'frontier-fixture.inc'),String.raw`
using w::CompletedFrontier;using w::Nonzero;
struct FrontierState{
 DWORD thread=GetCurrentThreadId();bool bound=true,running=false,recovery=false,frontierAvailable=true,wrongCurrent=false;unsigned reads=0;
 std::optional<c::Quote>pending;std::vector<int>completed{1};std::vector<w::CompletedTrade>completedTrades; c::Digest frontierFingerprint{1};stonks::clientcharacter::LocalCharacter character;std::optional<w::EpochData> epoch;
 FrontierState(){const auto q=Quote();completedTrades.push_back({q,Receipt(q),0,w::Code::Applied,{}});character.affinity.remoteWorld=q.context.world;character.affinity.player=q.context.player;character.affinity.session=q.context.session;character.affinity.incarnation=q.incarnation;}
 void Same(){++reads;if(wrongCurrent)throw 1;}
 void ProbeJournalFailure(bool fail){using Impl=FrontierState;`+ioGuard+String.raw`if(fail)throw 1;attempt.done=true;}
};
struct FrontierFixture{FrontierState state;FrontierState*impl_=&state;std::optional<CompletedFrontier> CompletedForCheckpoint()const noexcept;};
`+getter+String.raw`
void CheckFrontier(){
 FrontierFixture f;auto first=f.CompletedForCheckpoint();Check(first&&first->ordinal==1&&first->trades.size()==1&&f.state.reads==1,"actual frontier getter copies completed resolution after binding revalidation");Check(!first->nativeSaveCorrespondence&&!first->crashRecoveryComplete&&!first->serverWalletValidated&&!first->wholeActorReady,"frontier never asserts save or wallet authority");first->trades[0].localFee=999;Check(f.CompletedForCheckpoint()->trades[0].localFee==0,"returned frontier is detached immutable copy");
 FrontierFixture empty;empty.state.completed.clear();empty.state.completedTrades.clear();empty.state.frontierFingerprint=*w::InitialFrontier(empty.state.character);const auto zero=empty.CompletedForCheckpoint();Check(zero&&zero->ordinal==0&&zero->trades.empty(),"fresh bound wallet exposes a zero-trade frontier without a fabricated trade");
 const auto deny=[](auto mutate){FrontierFixture x;mutate(x.state);Check(!x.CompletedForCheckpoint(),"actual getter rejects incomplete or stale wallet boundary");};
 deny([](auto&s){s.thread=0;});deny([](auto&s){++s.thread;});deny([](auto&s){s.bound=false;});deny([](auto&s){s.running=true;});deny([](auto&s){s.pending=Quote();});deny([](auto&s){s.recovery=true;});deny([](auto&s){s.frontierAvailable=false;});deny([](auto&s){s.completedTrades.clear();});deny([](auto&s){s.completed.clear();});deny([](auto&s){s.frontierFingerprint={};});deny([](auto&s){s.wrongCurrent=true;});
 FrontierState io;try{io.ProbeJournalFailure(true);}catch(...){}Check(io.recovery&&!io.frontierAvailable&&!io.pending,"actual journal I/O failure guard preserves ambiguity even before pending assigned");FrontierState okay;okay.ProbeJournalFailure(false);Check(!okay.recovery,"actual durable journal completion does not fabricate recovery failure");
 auto local=f.state.character;auto trade=f.state.completedTrades[0];trade.journals.push_back({stonks::clientjournal::Phase::Applied,100,c::Digest{9}});const c::Digest prior{};const auto hash=w::FrontierDigest(prior,local,trade,1);Check(w::Nonzero(hash)&&hash==w::FrontierDigest(prior,local,trade,1),"actual frontier canonical digest deterministic");Check(hash!=w::FrontierDigest(prior,local,trade,2),"completed operation order bound to fingerprint");auto changed=trade;changed.receipt.id[2]=2;Check(hash!=w::FrontierDigest(prior,local,changed,1),"actual receipt identity bound to fingerprint");changed=trade;changed.journals[0].fingerprint[2]=1;Check(hash!=w::FrontierDigest(prior,local,changed,1),"exact durable journal bytes bound to fingerprint");changed=trade;changed.quote.generation++;Check(hash!=w::FrontierDigest(prior,local,changed,1),"issuer generation bound to fingerprint");changed=trade;changed.localFee++;Check(hash!=w::FrontierDigest(prior,local,changed,1),"actual local commission outcome bound to fingerprint");auto other=local;other.affinity.incarnation++;Check(hash!=w::FrontierDigest(prior,other,trade,1),"incarnation bound to fingerprint");other=local;other.localCreation.worldId[2]=1;Check(hash!=w::FrontierDigest(prior,other,trade,1),"original local creation identity bound to fingerprint");other=local;other.affinity.player[2]=1;Check(hash!=w::FrontierDigest(prior,other,trade,1),"player identity bound to fingerprint");auto earlier=prior;earlier[2]=1;Check(hash!=w::FrontierDigest(earlier,local,trade,1),"previous cumulative frontier bound to fingerprint");
}
`);console.log('PASS frontier publication/invalidation/readback ordering source checks; generated actual getter fixture.');
