// Included inside stonks::ledger after the existing trading transaction helpers.
namespace {
std::uint64_t FinancialDayKey(onboarding::Date d){
    if(!onboarding::ValidDate(d))throw DbError{20};
    return static_cast<std::uint64_t>(d.year)*10000+static_cast<unsigned>(d.month)*100+static_cast<unsigned>(d.day);
}
bool NextFinancialDate(onboarding::Date before,onboarding::Date after){
    if(!onboarding::ValidDate(before)||!onboarding::ValidDate(after))return false;
    auto civil=[](onboarding::Date d){return std::chrono::sys_days{std::chrono::year{d.year}/std::chrono::month{static_cast<unsigned>(d.month)}/std::chrono::day{static_cast<unsigned>(d.day)}};};
    return civil(after)-civil(before)==std::chrono::days{1};
}
bool NonzeroDigest(const Digest& d){return std::any_of(d.begin(),d.end(),[](auto b){return b!=0;});}
Digest FinancialDayFingerprint(const FinancialDay& day){
    std::string bytes="STONKS-FINANCIAL-DAY-v1";
    auto raw=[&](const auto& key){bytes.append(reinterpret_cast<const char*>(key.data()),key.size());};
    auto n=[&](std::uint64_t value){for(unsigned i=0;i<8;++i)bytes+=static_cast<char>(value>>(8*i));};
    raw(day.session);raw(day.world);n(day.expectedWorldRevision);raw(day.nativeExecutionFingerprint);
    n(day.market.revision);n(FinancialDayKey(day.market.date));n(day.market.companies.size());
    for(const auto& p:day.market.companies){raw(p.company);n(std::bit_cast<std::uint64_t>(p.unitPrice));}
    n(day.issuers.size());for(const auto& i:day.issuers){raw(i.id);n(i.revision);n(i.issued);n(i.outsideOwned);n(i.active?1:0);n(i.ordinaryLongLimit);}
    n(day.actors.size());for(const auto& a:day.actors){raw(a.player);n(a.expectedRevision);raw(a.beforeFingerprint);const auto encoded=trade::Encode(a.after);if(!encoded)throw DbError{20};n(encoded->size());bytes+=*encoded;}
    return HashBytes(bytes);
}
template<class S>std::optional<FinancialDayReceipt> FinancialDayRead(S& s,const Key& world,onboarding::Date date){
    const auto day=FinancialDayKey(date);Statement q(s.api,s.db,"SELECT fingerprint,native_fingerprint,world_revision,market_revision,actor_count FROM financial_days WHERE world=?1 AND day=?2");q.Blob(1,world);q.Integer(2,day);
    if(!q.Next())return {};FinancialDayReceipt out;out.date=date;out.fingerprint=TradeId<32>(q,0);out.nativeExecutionFingerprint=TradeId<32>(q,1);out.worldRevision=TradeNumber(q,2);out.marketRevision=TradeNumber(q,3);
    if(!NonzeroDigest(out.fingerprint)||!NonzeroDigest(out.nativeExecutionFingerprint)||!out.worldRevision||!out.marketRevision)throw DbError{20};
    Statement actors(s.api,s.db,"SELECT player,incarnation,actor_revision FROM financial_day_actors WHERE world=?1 AND day=?2 ORDER BY player");actors.Blob(1,world);actors.Integer(2,day);
    while(actors.Next()){if(out.actors.size()>=stonks::PlayerCapacity)throw DbError{20};FinancialDayReceipt::Actor a{TradeId<16>(actors,0),TradeNumber(actors,1),TradeNumber(actors,2)};if(!ValidKey(a.player)||!a.incarnation||!a.revision)throw DbError{20};out.actors.push_back(a);}if(out.actors.size()!=TradeNumber(q,4))throw DbError{20};return out;
}
}
std::optional<FinancialDayReceipt> ReceiptStore::ReadFinancialDay(const Key& world,onboarding::Date date){
    if(!ValidKey(world)||!onboarding::ValidDate(date))return {};try{return FinancialDayRead(*impl_,world,date);}catch(...){return {};}
}
FinancialDayResult ReceiptStore::CommitFinancialDay(const FinancialDay& input){
    if(!ValidKey(input.session)||!ValidKey(input.world)||input.expectedWorldRevision>=MaxExactId
        ||!NonzeroDigest(input.nativeExecutionFingerprint)||!onboarding::ValidDate(input.market.date)
        ||!input.market.revision||input.market.revision>MaxExactId||input.market.companies.empty()
        ||input.market.companies.size()>trade::MaxIssuers||input.issuers.size()>trade::MaxIssuers||input.actors.size()>stonks::PlayerCapacity)return {ResultCode::InvalidInput,{}};
    FinancialDay day=input;
    std::sort(day.market.companies.begin(),day.market.companies.end(),[](const auto& a,const auto& b){return a.company<b.company;});
    std::sort(day.issuers.begin(),day.issuers.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    std::sort(day.actors.begin(),day.actors.end(),[](const auto& a,const auto& b){return a.player<b.player;});
    std::vector<Key> active;
    for(std::size_t i=0;i<day.issuers.size();++i){const auto& x=day.issuers[i];
        if(!ValidKey(x.id)||!x.revision||x.revision>=MaxExactId||x.issued>MaxExactId||x.outsideOwned>x.issued||x.ordinaryLongLimit>MaxExactId||(x.active&&!x.issued)||(i&&day.issuers[i-1].id==x.id))return {ResultCode::InvalidInput,{}};if(x.active)active.push_back(x.id);}
    if(active.size()!=day.market.companies.size())return {ResultCode::InvalidInput,{}};
    for(std::size_t i=0;i<active.size();++i){const auto& p=day.market.companies[i];if(p.company!=active[i]||!std::isfinite(p.unitPrice)||p.unitPrice<=0||p.unitPrice>static_cast<double>(MaxExactId))return {ResultCode::InvalidInput,{}};}
    for(std::size_t i=0;i<day.actors.size();++i){const auto& a=day.actors[i];if(!ValidKey(a.player)||a.expectedRevision>=MaxExactId||!NonzeroDigest(a.beforeFingerprint)||!trade::Valid(a.after)||(i&&day.actors[i-1].player==a.player))return {ResultCode::InvalidInput,{}};
        for(const auto& p:a.after.positions)if(std::none_of(day.issuers.begin(),day.issuers.end(),[&](const auto& issuer){return issuer.id==p.issuer;}))return {ResultCode::InvalidInput,{}};}
    auto& s=*impl_;
    try{
        const auto fingerprint=FinancialDayFingerprint(day);Transaction tx(s.api,s.db);const auto [session,economic]=s.Meta();
        if(session!=day.session)return {ResultCode::WrongSession,{}};
        if(auto previous=FinancialDayRead(s,day.world,day.market.date))return previous->fingerprint==fingerprint
            ?FinancialDayResult{ResultCode::Duplicate,std::move(previous)}:FinancialDayResult{ResultCode::Conflict,{}};
        const auto trading=Trading(s);auto policy=s.Onboarding();
        if(!trading||trading->session!=session||trading->world!=day.world||!policy||policy->config.world!=day.world
            ||!policy->latest||!NextFinancialDate(policy->latest->date,day.market.date)
            ||economic!=day.expectedWorldRevision||day.market.revision<=trading->market)return {ResultCode::Conflict,{}};
        // Every active grant must already belong to this financial owner. A
        // cooperative NCG1/local wallet is not silently adopted or skipped.
        Statement roster(s.api,s.db,"SELECT g.player,g.incarnation,c.incarnation FROM character_grants g LEFT JOIN trade_capabilities c ON c.player=g.player AND c.incarnation=g.incarnation WHERE g.retired=0 ORDER BY g.player");
        std::size_t count=0;while(roster.Next()){
            if(count>=day.actors.size()||TradeId<16>(roster,0)!=day.actors[count].player||TradeNumber(roster,1)!=day.actors[count].after.incarnation||s.api.columnType(roster.value,2)!=1||TradeNumber(roster,2)!=day.actors[count].after.incarnation)return {ResultCode::Conflict,{}};++count;
        }if(count!=day.actors.size())return {ResultCode::Conflict,{}};
        for(const auto& a:day.actors){const auto old=s.Actor(a.player);if(!old||old->revision!=a.expectedRevision||HashBytes(old->bytes)!=a.beforeFingerprint)return {ResultCode::Conflict,{}};
            const auto state=trade::Decode(old->bytes);if(!state||state->incarnation!=a.after.incarnation||state->positions!=TradeBook(s,a.player))return {ResultCode::Conflict,{}};}
        for(const auto& issuer:day.issuers){const auto old=TradeIssuer(s,issuer.id);if(old&&!Conserved(s,*old))return {ResultCode::StorageFailure,{}};
            if(old&&(issuer.revision<old->revision||(static_cast<const trade::Issuer&>(*old)!=issuer&&issuer.revision==old->revision)))return {ResultCode::Conflict,{}};}
        if(onboarding::Observe(*policy,day.market)!=onboarding::Code::Accepted)return {ResultCode::InvalidInput,{}};
        // All validations above precede writes. Any later failure rolls back
        // both actors, supply, market/reference, frontier and receipt together.
        for(const auto& a:day.actors){Statement remove(s.api,s.db,"DELETE FROM trade_positions WHERE player=?1");remove.Blob(1,a.player);remove.Run();}
        Exec(s.api,s.db,"UPDATE trade_issuers SET active=0");
        for(const auto& x:day.issuers){Statement issuer(s.api,s.db,"INSERT INTO trade_issuers VALUES(?1,?2,?3,?4,?5,?6,?7) ON CONFLICT(issuer) DO UPDATE SET revision=excluded.revision,issued=excluded.issued,outside_owned=excluded.outside_owned,available=excluded.available,active=excluded.active,ordinary_long_limit=excluded.ordinary_long_limit");
            issuer.Blob(1,x.id);issuer.Integer(2,x.revision);issuer.Integer(3,x.issued);issuer.Integer(4,x.outsideOwned);issuer.Integer(5,x.issued-x.outsideOwned);issuer.Integer(6,x.active?1:0);issuer.Integer(7,x.ordinaryLongLimit);issuer.Run();}
        FinancialDayReceipt receipt;receipt.date=day.market.date;receipt.worldRevision=economic+1;receipt.marketRevision=day.market.revision;receipt.fingerprint=fingerprint;receipt.nativeExecutionFingerprint=day.nativeExecutionFingerprint;
        for(const auto& a:day.actors){const auto encoded=trade::Encode(a.after);if(!encoded)throw DbError{20};Statement actor(s.api,s.db,"UPDATE actors SET revision=?1,state=?2 WHERE player=?3");actor.Integer(1,a.expectedRevision+1);actor.Blob(2,*encoded);actor.Blob(3,a.player);actor.Run();
            for(const auto& p:a.after.positions){Statement position(s.api,s.db,"INSERT INTO trade_positions VALUES(?1,?2,?3,?4)");position.Blob(1,a.player);position.Blob(2,p.issuer);position.Integer(3,p.quantity);position.Integer(4,p.costBasis);position.Run();}receipt.actors.push_back({a.player,a.after.incarnation,a.expectedRevision+1});}
        Exec(s.api,s.db,"UPDATE trade_issuers SET available=issued-outside_owned-(SELECT coalesce(sum(quantity),0) FROM trade_positions WHERE issuer=trade_issuers.issuer)");
        if(Scalar(s.api,s.db,"SELECT count(*) FROM trade_issuers")>1024)return {ResultCode::Capacity,{}};
        s.WritePolicy(*policy);Statement market(s.api,s.db,"UPDATE trade_world SET market_revision=?1 WHERE singleton=1");market.Integer(1,day.market.revision);market.Run();AdvanceEconomicWorld(s,economic);
        const auto key=FinancialDayKey(day.market.date);Statement save(s.api,s.db,"INSERT INTO financial_days VALUES(?1,?2,?3,?4,?5,?6,?7,?8)");save.Blob(1,day.world);save.Integer(2,key);save.Blob(3,day.session);save.Blob(4,fingerprint);save.Blob(5,day.nativeExecutionFingerprint);save.Integer(6,receipt.worldRevision);save.Integer(7,receipt.marketRevision);save.Integer(8,receipt.actors.size());save.Run();
        for(const auto& a:receipt.actors){Statement saved(s.api,s.db,"INSERT INTO financial_day_actors VALUES(?1,?2,?3,?4,?5)");saved.Blob(1,day.world);saved.Integer(2,key);saved.Blob(3,a.player);saved.Integer(4,a.incarnation);saved.Integer(5,a.revision);saved.Run();}
        tx.Commit();return {ResultCode::Committed,std::move(receipt)};
    }catch(const DbError& e){return {ErrorCode(e.code),{}};}catch(...){return {ResultCode::StorageFailure,{}};}
}
