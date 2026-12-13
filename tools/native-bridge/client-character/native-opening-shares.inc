    // Only the completed, fresh local character enters this path. A load
    // must prove its existing issuer bindings through the resume epoch.
    struct OpeningPlan {
        titlemenu::ClientLocalAuthority owner;
        std::int64_t controller=-1;
        std::array<std::uint64_t,custody::MaxIssuers> native{};
        std::array<double,custody::MaxIssuers> basis{},prices{};
        custody::OpeningShares requested{};
        double budget=0;
        std::uint64_t request=0,retryAt=0;
        bool applied=false;
    };
    std::optional<OpeningPlan> openingPlan;
    std::vector<clientwallet::HeldIssuer> openingPositions;
    const char* openingStage="initial";
    bool openingSave=false,openingFailed=false;

    Opening PrepareOpening(const clientcharacter::LocalCharacter& local,const clientworld::Snapshot& frame){
        openingStage="binding";
        const auto& owner=local.affinity;
        const auto joined=session->GetJoinBootstrap();
        ClosureNeed(!character&&joined&&Same(owner,*joined)&&frame.world==owner.remoteWorld&&frame.session==owner.session);
        const auto held=NativeHoldings();
        if(!openingPlan){
            if(std::none_of(held.begin(),held.end(),[](auto n){return n!=0;}))return Opening::Empty;
            openingStage="native_trait";
            const auto traits=ReadGlobal("traits");
            ClosureNeed(traits.m_Kind==VALUE_OBJECT&&engine->CallBuiltin("variable_struct_exists",{traits,RValue("true_businessman")}).ToBoolean()
                &&engine->CallBuiltin("variable_struct_get",{traits,RValue("true_businessman")}).ToBoolean());
            openingStage="native_basis";
            OpeningPlan plan;plan.owner=owner;plan.controller=local.controller;plan.native=held;
            // The native roll is priced against temporary local companies.
            // Keep each slot's invested yen and buy whole shares in the host
            // market. Unlisted, unaffordable and unavailable lots stay cash.
            for(unsigned i=0;i<held.size();++i){
                if(!held[i])continue;
                plan.basis[i]=ClosureNumber(ClosureCell("company_ac_average",i));
                ClosureNeed(plan.basis[i]>0&&ClosureNumber(ClosureCell("company_short",i))==0);
                const auto amount=plan.basis[i]*static_cast<double>(held[i]);
                plan.budget+=amount;
                ClosureNeed(std::isfinite(plan.budget)&&plan.budget<=static_cast<double>(custody::Max));
                if(i>=frame.companies.size())continue;
                const auto& issuer=frame.companies[i];
                if(issuer.slot!=i||issuer.liquidation==1||issuer.name.empty()||!issuer.generation||!issuer.issued||issuer.capitalization<=0)continue;
                const auto price=issuer.capitalization/static_cast<double>(issuer.issued);
                ClosureNeed(std::isfinite(price)&&price>0);
                const auto quantity=(std::min)(std::floor(amount/price),static_cast<double>(issuer.issued));
                if(quantity<1)continue;
                plan.prices[i]=price;
                plan.requested[i]={issuer.generation,static_cast<std::uint64_t>(quantity)};
            }
            openingPlan=std::move(plan);
        }
        auto& plan=*openingPlan;
        ClosureNeed(plan.owner==owner&&plan.controller==local.controller);
        if(plan.applied)return Opening::Confirmed;
        ClosureNeed(held==plan.native);
        std::array<std::uint64_t,custody::MaxIssuers> approved{};
        if(std::any_of(plan.requested.begin(),plan.requested.end(),[](auto r){return r.quantity!=0;})){
            openingStage="registration";
            if(!plan.request){
                if(GetTickCount64()<plan.retryAt)return Opening::Waiting;
                auto request=clientcustody::RegisterRequest(owner.configurationRevision,owner.incarnation);
                request.pop_back();
                request+=",\"openingShares\":\""+custody::EncodeOpeningShares(plan.requested)+"\"}";
                plan.request=session->SubmitNativeAction(request).value_or(0);
                return Opening::Waiting;
            }
            const auto reply=session->TakeNativeActionResultFor(plan.request);
            if(!reply)return Opening::Waiting;
            plan.request=0;
            ClosureNeed(Same(owner,reply->source));
            if(reply->delivery!=game::NativeActionDelivery::Receipt||
               clientcustody::ReadError(reply->json)=="custody_world_not_ready"){
                plan.retryAt=GetTickCount64()+300;return Opening::Waiting;
            }
            if(clientcustody::ReadError(reply->json)=="opening_market_changed"){
                openingPlan.reset();return Opening::Waiting;
            }
            const auto status=clientcustody::ReadStatus(reply->json,{owner.remoteWorld,owner.session,owner.player},owner.incarnation);
            ClosureNeed(status&&status->revisions.playerRevision==0);
            openingStage="host_positions";
            for(const auto& position:status->positions){
                bool matched=false;
                for(unsigned i=0;i<frame.companies.size();++i){
                    const auto& lot=plan.requested[i];
                    if(!lot.quantity||lot.generation!=position.generation||
                       gameplay::FreshWorldIssuer(frame.world,i,lot.generation)!=position.issuer)continue;
                    ClosureNeed(!approved[i]&&position.quantity&&position.quantity<=lot.quantity&&frame.companies[i].generation==lot.generation);
                    approved[i]=position.quantity;matched=true;break;
                }
                ClosureNeed(matched);
            }
            for(unsigned i=0;i<approved.size();++i)if(approved[i]){
                const auto generation=plan.requested[i].generation;
                openingPositions.push_back({gameplay::FreshWorldIssuer(frame.world,i,generation),generation,approved[i],i});
            }
        }
        openingStage="local_allocation";
        double spent=0;
        for(unsigned i=0;i<held.size();++i)if(held[i]){
            ClosureNeed(ClosureNumber(ClosureCell("company_ac_average",i))==plan.basis[i]);
            spent+=static_cast<double>(approved[i])*plan.prices[i];
        }
        const auto before=ClosureNumber(ReadGlobal("money"));
        const auto cash=before+std::round(plan.budget-spent);
        ClosureNeed(std::isfinite(cash)&&cash>=before&&cash<=static_cast<double>(custody::Max));
        try{
            for(unsigned i=0;i<held.size();++i)if(held[i]){
                ClosureSet("company_ac",i,RValue(static_cast<double>(approved[i])));
                const auto average=approved[i]?plan.prices[i]:0.0;
                ClosureSet("company_ac_average",i,RValue(average));
                ClosureNeed(ClosureNumber(ClosureCell("company_ac_average",i))==average);
            }
            Global("money",RValue(cash));
            ClosureNeed(NativeHoldings()==approved&&ClosureNumber(ReadGlobal("money"))==cash);
        }catch(...){
            for(unsigned i=0;i<held.size();++i)if(held[i]){
                ClosureSet("company_ac",i,RValue(static_cast<double>(held[i])));
                ClosureSet("company_ac_average",i,RValue(plan.basis[i]));
            }
            Global("money",RValue(before));throw;
        }
        plan.applied=true;openingSave=true;
        if(callbacks.log)callbacks.log("native_opening_shares confirmed lots="+std::to_string(
            std::count_if(approved.begin(),approved.end(),[](auto n){return n!=0;})));
        return Opening::Confirmed;
    }
