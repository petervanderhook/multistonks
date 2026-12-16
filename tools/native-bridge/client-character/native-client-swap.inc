    // The host settles cash as a cumulative signed balance. Asset history is
    // replayed one revision at a time. Both watermarks travel with the native
    // character, so reconnecting does not grant another copy of a transfer.
    struct SwapCell {const char* name;unsigned slot;double before,after;};
    std::vector<custody::SplitReceipt> pendingTransfers;
    struct SwapClient {
        std::uint64_t request=0,next=0,peer=0;
        std::optional<game::NativeActionResult> response;
        std::string state,id,rows,operation,assets;
        std::vector<SwapCell> writes;
        bool foreground=false,locked=false,applied=false;
    } swap;
    static std::string AssetLabels(const std::vector<TradeAsset>& items){
        std::string out="[";
        for(const auto& item:items){
            if(out.size()>1)out+=',';
            out+="["+std::to_string(item.slot)+","+std::to_string(item.generation)+",\""+item.label+"\"";
            if(item.artRarity>=0)out+=","+std::to_string(item.artRarity);
            out+="]";
        }
        return out+"]";
    }
    static const char* AssetListName(bool art){return art?"art_collection":"cars";}
    std::vector<std::string> AssetList(bool art){
        const auto list=ReadGlobal(AssetListName(art));
        const double count=ClosureNumber(engine->CallBuiltin("ds_list_size",{list}));
        ClosureNeed(count>=0&&count<=4096&&count==std::floor(count));
        std::vector<std::string> out;
        for(unsigned i=0;i<count;++i){
            auto item=engine->CallBuiltin("ds_list_find_value",{list,RValue(double(i))});
            ClosureNeed(item.m_Kind==VALUE_STRING);
            auto row=item.ToString();
            ClosureNeed(!row.empty()&&row.size()<=1024&&ClosureNumber(engine->CallBuiltin("string_byte_length",{item}))==row.size());
            out.push_back(std::move(row));
        }
        return out;
    }
    void RefreshAssetLabels(){
        std::vector<TradeAsset> available;
        for(const bool art:{false,true}){
            const auto rows=AssetList(art);
            const unsigned first=art?custody::SwapArt:custody::SwapCar;
            const unsigned end=art?custody::SwapLimit:custody::SwapArt;
            for(unsigned i=0;i<rows.size()&&i<end-first;++i)
                if(auto item=TradeAssetRow(first+i,rows[i],true))available.push_back(std::move(*item));
        }
        Global("stonks_mp_trade_assets",RValue(AssetLabels(available)));
    }
    std::optional<std::string> OfferAssets(const std::vector<custody::SwapLeg>& legs){
        std::string encoded;
        for(const auto& leg:legs)if(leg.slot>=custody::SwapCar){
            const bool art=leg.slot>=custody::SwapArt;
            const unsigned index=leg.slot-(art?custody::SwapArt:custody::SwapCar);
            const auto rows=AssetList(art);
            if(!leg.give||index>=rows.size())return {};
            const auto item=TradeAssetRow(leg.slot,rows[index],true);
            if(!item||item->generation!=leg.generation)return {};
            if(!encoded.empty())encoded+=';';
            encoded+=std::to_string(leg.slot)+"|"+item->wire;
        }
        if(!ValidTradeAssets(encoded,legs))return {};
        return encoded;
    }
    struct AssetEdit {
        bool art=false;
        std::vector<std::string> before,after;
    };
    std::vector<AssetEdit> AssetChanges(const std::vector<TradeAsset>& assets,bool receive){
        std::vector<AssetEdit> edits;
        for(const bool art:{false,true}){
            AssetEdit edit;
            edit.art=art;
            for(auto it=assets.rbegin();it!=assets.rend();++it){
                if((it->slot>=custody::SwapArt)!=art)continue;
                if(edit.before.empty()&&edit.after.empty()){
                    edit.before=AssetList(art);
                    edit.after=edit.before;
                }
                if(receive){
                    ClosureNeed(edit.after.size()<4096);
                    edit.after.push_back(it->native);
                }else{
                    // Slots are strictly ordered. Removing high indices first
                    // preserves every remaining selection, including duplicates.
                    const auto index=it->slot-(art?custody::SwapArt:custody::SwapCar);
                    ClosureNeed(index<edit.after.size());
                    const auto current=TradeAssetRow(it->slot,edit.after[index],true);
                    ClosureNeed(current&&current->generation==it->generation);
                    edit.after.erase(edit.after.begin()+index);
                }
            }
            if(edit.before!=edit.after)edits.push_back(std::move(edit));
        }
        return edits;
    }
    void SetAssetList(bool art,const std::vector<std::string>& rows){
        const auto list=ReadGlobal(AssetListName(art));
        engine->CallBuiltin("ds_list_clear",{list});
        for(const auto& row:rows)engine->CallBuiltin("ds_list_add",{list,RValue(row)});
        ClosureNeed(AssetList(art)==rows);
    }
    std::uint64_t AssetRevision(){
        const auto value=ClosureNumber(ReadGlobal("stonks_mp_asset_revision"));
        ClosureNeed(value>=0&&std::floor(value)==value);
        return static_cast<std::uint64_t>(value);
    }
    // car is global, but koef_car belongs to this player's o_control.
    // Check the instance before telling the other side we're ready to commit.
    std::optional<RValue> LastCarController(const std::vector<AssetEdit>& edits){
        for(const auto& e:edits)if(!e.art){
            ClosureNumber(ReadGlobal("car"));
            if(!e.after.empty())continue;
            const auto type=engine->CallBuiltin("asset_get_index",{RValue("o_control")});
            ClosureNeed(character&&ClosureNumber(engine->CallBuiltin("instance_number",{type}))==1);
            const auto control=engine->CallBuiltin("instance_find",{type,RValue(0.0)});
            const auto id=engine->CallBuiltin("variable_instance_get",{control,RValue("id")});
            ClosureNeed((Numeric(id)||id.m_Kind==VALUE_REF)&&id.ToInt64()==character->controller);
            ClosureNumber(engine->CallBuiltin("variable_instance_get",{control,RValue("koef_car")}));
            return control;
        }
        return {};
    }
    bool PrepareSwap(std::string& held){
        const auto frame=CurrentUiWorld();
        if(!frame||!observedAllocation||NativeHoldings()!=*observedAllocation)return false;
        const auto legs=custody::ParseSwapRows(swap.rows);
        if(legs.empty())return false;
        const auto assets=ParseTradeAssets(swap.assets,legs,!legs.back().give);
        if(!assets)return false;
        try{LastCarController(AssetChanges(*assets,!legs.back().give));}catch(...){return false;}
        return PlanSwapShares(legs,*observedAllocation,held,false);
    }
    bool PlanSwapShares(const std::vector<custody::SwapLeg>& legs,const std::array<std::uint64_t,30>& holdings,
                        std::string& held,bool restoring){
        const auto frame=CurrentUiWorld();
        ClosureNeed(frame.has_value());
        double basis=0,received=0,required=0;
        swap.writes.clear();
        if(!restoring&&legs.front().Stock()&&(TradingBan().value_or(true)||WorkUnavailable(*frame).value_or(true)))return false;
        for(const auto& l:legs){
            if(!l.Stock()){
                if(l.give&&(l.slot==custody::SwapCash||l.slot==custody::SwapMonthly))
                    required+=double(l.quantity*l.generation);
                continue;
            }
            if(l.slot>=frame->companies.size()||frame->companies[l.slot].generation!=l.generation
               ||frame->companies[l.slot].liquidation==1
               ||ClosureNumber(ClosureCell("stonks_mp_native_company_generations",l.slot))!=l.generation)return false;
            const auto n=holdings[l.slot];
            if(!held.empty())held+=',';
            held+=std::to_string(n);
            if(l.give){
                if(n<l.quantity)return false;
                basis+=ClosureNumber(ClosureCell("company_ac_average",l.slot))*l.quantity;
            }else received+=static_cast<double>(l.quantity);
        }
        if(!restoring&&required&&ClosureNumber(ReadGlobal("money"))<required)return false;
        basis+=required;
        if(!(basis>=0&&basis<=custody::Max))return false;
        for(const auto& l:legs)if(l.Stock()){
            const auto count=static_cast<double>(holdings[l.slot]);
            const auto q=static_cast<double>(l.quantity);
            const auto after=l.give?count-q:count+q;
            const auto price=ClosureNumber(ClosureCell("company_ac_average",l.slot));
            const auto next=l.give?(after?price:0.0):(count*price+basis*(q/received))/after;
            if(after>custody::Max||!(next>=0&&after*next<=custody::Max))return false;
            swap.writes.push_back({"company_ac",l.slot,count,after});
            swap.writes.push_back({"company_ac_average",l.slot,price,next});
            if(!l.give){
                const auto bought=ClosureNumber(ClosureCell("company_ac_bought_number",l.slot));
                if(bought+q>custody::Max)return false;
                swap.writes.push_back({"company_ac_bought_number",l.slot,bought,bought+q});
            }
        }
        return true;
    }
    void ApplySwap(const gameplay::actionjson::Object& data,bool committed,bool live){
        namespace aj=gameplay::actionjson;
        ClosureNeed(phase==Phase::Idle);
        const auto net=aj::String(data,"net");
        if(!net){ClosureNeed(!committed);return;}
        std::int64_t balance=0;
        const auto end=net->data()+net->size();
        auto [ptr,ec]=std::from_chars(net->data(),end,balance);
        ClosureNeed(ec==std::errc{}&&ptr==end);
        const auto previous=ClosureNumber(ReadGlobal("stonks_mp_swap_net"));
        const auto delta=custody::SwapDelta(previous,balance);
        ClosureNeed(delta.has_value());
        const auto revision=aj::Integer(data,"revision").value_or(0);
        const auto saved=AssetRevision();
        const bool apply=revision>saved;
        if(!pendingTransfers.empty()&&!apply)return;
        if(!apply&&!*delta)return;
        std::vector<AssetEdit> edits;
        if(apply){
            const auto rows=aj::String(data,committed?"legs":"historyLegs");
            const auto payload=aj::String(data,committed?"assets":"historyAssets");
            ClosureNeed(rows&&payload);
            const auto legs=custody::ParseSwapRows(*rows);
            ClosureNeed(!legs.empty());
            if(!pendingTransfers.empty()){
                // A transfer committed between this checkpoint and the crash.
                // The independent custody receipts must match every stock leg
                // and the loaded cells before replaying cash, stock and assets.
                ClosureNeed(revision==pendingTransfers.front().worldRevision);
                const auto holdings=NativeHoldings();
                std::size_t i=0;
                for(const auto& leg:legs)if(leg.Stock()){
                    ClosureNeed(i<pendingTransfers.size());
                    const auto& r=pendingTransfers[i++];
                    ClosureNeed(r.Valid()&&r.Swap()&&r.swapSlot==leg.slot&&r.generation==leg.generation
                        &&r.worldRevision==revision&&holdings[leg.slot]==r.before
                        &&(r.before>r.after)==leg.give
                        &&(leg.give?r.before-r.after:r.after-r.before)==leg.quantity);
                }
                std::string unused;
                ClosureNeed(i==pendingTransfers.size()&&PlanSwapShares(legs,holdings,unused,true));
                live=true;
            }
            const bool receive=!legs.back().give;
            const auto assets=ParseTradeAssets(*payload,legs,receive);
            ClosureNeed(assets.has_value());
            edits=AssetChanges(*assets,receive);
            if(live)for(const auto& l:legs)if(l.Stock())
                ClosureNeed(ClosureNumber(ClosureCell("stonks_mp_native_company_generations",l.slot))==l.generation);
        }
        const bool shares=apply&&live&&!swap.writes.empty();
        if(shares)for(const auto& w:swap.writes)ClosureNeed(ClosureNumber(ClosureCell(w.name,w.slot))==w.before);
        struct Scalar {const char* name;double before,after;};
        std::vector<Scalar> changes;
        auto stage=[&](const char* name,double after){
            ClosureNeed(std::isfinite(after)&&std::abs(after)<=custody::Max);
            changes.push_back({name,ClosureNumber(ReadGlobal(name)),after});
        };
        if(*delta){
            stage("money",ClosureNumber(ReadGlobal("money"))+*delta);
            stage("stonks_mp_swap_net",double(balance));
        }
        const auto control=LastCarController(edits);
        const auto carFactor=[&]{return ClosureNumber(engine->CallBuiltin("variable_instance_get",{*control,RValue("koef_car")}));};
        const auto setCarFactor=[&](double n){engine->CallBuiltin("variable_instance_set",{*control,RValue("koef_car"),RValue(n)});};
        const double oldFactor=control?carFactor():0.0;
        for(const auto& e:edits)if(!e.art){
            if(e.after.empty())stage("car",0);
            else if(e.before.empty())stage("car",1);
        }
        if(apply)stage("stonks_mp_asset_revision",double(revision));
        try{
            if(shares)for(const auto& w:swap.writes)ClosureSet(w.name,w.slot,RValue(w.after));
            if(shares)for(const auto& w:swap.writes)ClosureNeed(ClosureNumber(ClosureCell(w.name,w.slot))==w.after);
            for(const auto& e:edits)SetAssetList(e.art,e.after);
            if(control){setCarFactor(0);ClosureNeed(carFactor()==0);}
            for(const auto& c:changes){
                Global(c.name,RValue(c.after));
                ClosureNeed(ClosureNumber(ReadGlobal(c.name))==c.after);
            }
        }catch(...){
            if(control)setCarFactor(oldFactor);
            for(const auto& c:changes)Global(c.name,RValue(c.before));
            if(shares)for(const auto& w:swap.writes)ClosureSet(w.name,w.slot,RValue(w.before));
            for(const auto& e:edits)SetAssetList(e.art,e.before);
            throw;
        }
        if(shares){observedAllocation.reset();pendingTransfers.clear();}
        tradeCheckpoint.reset();Set(Phase::Checkpoint);
        Status(committed?"Trade completed.":apply?"Trade restored.":"Trade payment settled.",true);
    }
    struct Review {
        std::uint64_t peer=0;
        std::string rows,assets;
        bool approved=false;
    };
    std::map<std::string,Review> reviews;
    static bool TradeId(std::string_view id){
        return id.size()==32&&id.find_first_not_of("0123456789abcdef")==id.npos;
    }
    void TradeList(std::string_view pending){
        std::set<std::string> ids;
        std::set<std::uint64_t> peers;
        std::string list="[";
        while(!pending.empty()){
            const auto end=pending.find(';');
            const auto part=pending.substr(0,end);
            pending.remove_prefix(end==pending.npos?pending.size():end+1);
            const auto sep=part.find('|');
            ClosureNeed(sep!=part.npos&&part.size()>sep+34&&part[sep+33]=='|');
            std::uint64_t peer=0;
            const auto [p,ec]=std::from_chars(part.data(),part.data()+sep,peer);
            const std::string id(part.substr(sep+1,32)),state(part.substr(sep+34));
            ClosureNeed(ec==std::errc{}&&p==part.data()+sep&&peer&&peer<=custody::MaxPlayers
                &&TradeId(id)&&ids.size()<20&&ids.insert(id).second&&peers.insert(peer).second
                &&(state=="incoming"||state=="outgoing"||state=="confirm"||state=="done"));
            if(list.size()>1)list+=',';
            list+="["+std::to_string(peer)+",\""+id+"\",\""+state+"\"]";
        }
        std::erase_if(reviews,[&](const auto& item){return !ids.contains(item.first);});
        Global("stonks_mp_trade_list",RValue(list+"]"));
    }
    void SwapNotice(std::string_view state){
        Global("stonks_mp_swap_reply",RValue("{\"state\":\""+std::string(state)+"\",\"peer\":"+
            std::to_string(swap.peer)+",\"id\":\""+swap.id+"\"}"));
    }
    void RejectSwap(){
        Global("stonks_mp_swap_request",RValue(""));
        SwapNotice("error");
        Status("Trade unavailable. Review your cash and items.",true);
        swap={};swap.next=GetTickCount64()+500;
    }
    void TickSwap(){
        namespace aj=gameplay::actionjson;
        const auto now=GetTickCount64();
        // Property settlement can wait for outstanding trade requests. Drain
        // the reply first, then defer any wallet writes until it is safe.
        if(swap.request){
            swap.response=session->TakeNativeActionResultFor(swap.request);
            if(!swap.response)return;
            swap.request=0;
        }
        if(phase!=Phase::Idle||basket||order||pendingRequest||ClosureBusy()||AllocationBusy()||
           CheckpointBusy()||(!swap.locked&&!AllocationReady())||wallet->BlocksNativeTrading())return;
        if(swap.response){
            const auto result=std::move(swap.response);
            swap.response.reset();swap.next=now+1000;
            const auto data=aj::Parse(result->json);
            const auto state=data?aj::String(*data,"state"):nullptr;
            if(!state||!Same(character->affinity,result->source)){
                if(swap.locked||swap.applied)return;
                if(swap.foreground)RejectSwap();
                else {swap={};swap.next=now+2500;}
                return;
            }
            const auto list=aj::String(*data,"pending");
            ClosureNeed(list!=nullptr);
            TradeList(*list);
            if(*state=="idle"){
                const bool replay=aj::Integer(*data,"revision").has_value();
                if(replay&&swap.locked){
                    // A lost confirmation can return the matching durable record
                    // before the normal reply. Only apply this exact reservation.
                    const auto id=aj::String(*data,"historyId");
                    const auto rows=aj::String(*data,"historyLegs");
                    const auto assets=aj::String(*data,"historyAssets");
                    ClosureNeed(id&&*id==swap.id&&rows&&*rows==swap.rows&&assets&&*assets==swap.assets);
                }
                ApplySwap(*data,false,replay&&swap.locked);
                if(!swap.id.empty()&&!swap.applied&&!replay)Status("Trade ended without a transfer.",true);
                if(swap.foreground||swap.locked)SwapNotice("idle");
                swap={};
                const auto contacts=ReadGlobal("stonks_mp_swap_poll");
                swap.next=now+(replay?150:(!list->empty()||(Numeric(contacts)&&contacts.ToDouble()==1))?1100:6000);
                return;
            }
            const auto id=aj::String(*data,"id"),rows=aj::String(*data,"legs"),assets=aj::String(*data,"assets");
            const auto peer=aj::Integer(*data,"peer");
            ClosureNeed(id&&TradeId(*id)&&rows&&assets&&peer&&*peer&&*peer<=custody::MaxPlayers
                &&(*state=="incoming"||*state=="outgoing"||*state=="confirm"||*state=="done"));
            const auto legs=custody::ParseSwapRows(*rows);
            ClosureNeed(!legs.empty());
            const auto items=ParseTradeAssets(*assets,legs,!legs.back().give);
            ClosureNeed(items.has_value());
            if(swap.locked)ClosureNeed(*id==swap.id&&*rows==swap.rows&&*assets==swap.assets&&*peer==swap.peer);
            const bool requested=swap.foreground&&swap.peer==*peer&&(swap.operation=="offer"||swap.id==*id);
            if(swap.foreground&&!requested)SwapNotice("error");
            if(requested&&swap.operation=="offer"&&*state=="outgoing"&&*rows==swap.rows&&*assets==swap.assets)
                reviews[*id]={*peer,*rows,*assets,true};
            if(requested&&*state=="incoming")reviews[*id]={*peer,*rows,*assets,false};
            swap.state=*state;swap.id=*id;swap.rows=*rows;swap.peer=*peer;swap.assets=*assets;
            if(*state=="done"&&!swap.applied){
                ClosureNeed(aj::Integer(*data,"revision").value_or(0)>0);
                ApplySwap(*data,true,swap.locked);
                swap.applied=true;swap.locked=false;
                reviews.erase(*id);SwapNotice("done");
            }else if(!swap.locked&&!swap.applied)ApplySwap(*data,false,false);
            if(requested&&*state!="done"){
                const auto reply=R"({"state":")"+swap.state+"\",\"id\":\""+swap.id+"\",\"legs\":\""+swap.rows
                    +"\",\"peer\":"+std::to_string(swap.peer)+",\"assets\":"+AssetLabels(*items)+"}";
                Global("stonks_mp_swap_reply",RValue(reply));
            }
            swap.foreground=false;
            if(!swap.locked&&!swap.applied&&*state!="confirm")swap={};
            swap.next=now+(*state=="confirm"?150:900);
        }
        if(phase!=Phase::Idle)return;
        const auto refresh=ReadGlobal("stonks_mp_trade_assets_request");
        if(Numeric(refresh)&&refresh.ToDouble()==1){
            Global("stonks_mp_trade_assets_request",RValue(0.0));
            try{RefreshAssetLabels();}catch(...){Global("stonks_mp_trade_assets",RValue("[]"));}
        }
        std::string op="poll",held;
        const auto command=ReadGlobal("stonks_mp_swap_request");
        const bool ui=pendingTransfers.empty()&&!swap.locked&&!swap.applied&&swap.state!="confirm"&&command.m_Kind==VALUE_STRING&&!command.ToString().empty();
        if(ui){
            const auto data=aj::Parse(command.ToString());
            const auto choice=data?aj::String(*data,"op"):nullptr;
            const auto token=data?aj::String(*data,"id"):nullptr;
            const auto rows=data?aj::String(*data,"legs"):nullptr;
            const auto peer=data?aj::Integer(*data,"peer"):std::nullopt;
            if(!choice||!peer||!*peer||*peer>custody::MaxPlayers||!token||(!token->empty()&&!TradeId(*token))){RejectSwap();return;}
            swap={};swap.peer=*peer;swap.id=*token;
            if(rows&&*choice=="offer"&&token->empty()&&!custody::ParseSwapRows(*rows).empty()){
                const auto assets=OfferAssets(custody::ParseSwapRows(*rows));
                if(!assets){RejectSwap();return;}
                swap.rows=*rows;swap.assets=*assets;op="offer";
            }else if(*choice=="review"&&!token->empty())op="poll";
            else if(*choice=="decline"&&!token->empty())op="decline";
            else if(*choice=="accept"&&rows){
                auto it=reviews.find(*token);
                if(it==reviews.end()||it->second.peer!=*peer||it->second.rows!=*rows){RejectSwap();return;}
                swap.rows=it->second.rows;swap.assets=it->second.assets;op="accept";
            }else{RejectSwap();return;}
        }else if(swap.applied)op="ack";
        else if(!swap.locked&&swap.state=="confirm"){
            if(!TradeQuiet())return;
            const auto it=reviews.find(swap.id);
            if(it==reviews.end()||!it->second.approved||it->second.peer!=swap.peer||it->second.rows!=swap.rows||
               it->second.assets!=swap.assets||!PrepareSwap(held))op="decline";
            else op="ready";
        }else if(now<swap.next)return;
        const auto body=R"({"kind":"stock_swap","op":")"+op+"\",\"id\":\""+swap.id
            +"\",\"peer\":"+std::to_string(swap.peer)+",\"legs\":\""+swap.rows+"\",\"held\":\""+held
            +"\",\"assets\":\""+swap.assets+"\",\"assetRevision\":"+std::to_string(AssetRevision())
            +",\"incarnation\":"+std::to_string(character->affinity.incarnation)+"}";
        if(auto request=session->SubmitNativeAction(body)){
            swap.request=*request;swap.operation=op;swap.foreground=ui;
            if(ui)Global("stonks_mp_swap_request",RValue(""));
            if(op=="accept")reviews.at(swap.id).approved=true;
            if(op=="ready")swap.locked=true;
        }
    }
