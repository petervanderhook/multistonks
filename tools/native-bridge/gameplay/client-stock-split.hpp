#pragma once
#include "native-company-charts.hpp"
#include "private-corporate-action.hpp"

namespace stonks::gameplay {
// Engine thread only, after a successful host mirror and before any save.
// Use only the host ratio and the same issuer's previous authenticated supply.
// Every private value is read from this character. No money changes hands.
inline unsigned ApplyClientSplits(YYTK::YYTKInterface& e,const clientworld::Snapshot& previous,
                                  const companycharts::Frame& current){
    using namespace YYTK;
    using namespace privatecorporate;
    const auto& world=current.world;
    if(!current.market||!current.market->news||!current.market->news->ready||
       previous.world!=world.world||previous.session!=world.session||
       std::floor(previous.clock.nativeDate)==std::floor(world.clock.nativeDate))return 0;
    struct Write {RValue array;unsigned slot;double before,after;};
    std::vector<Write> writes;
    auto cell=[&](RValue& array,unsigned slot){
        RValue* v=nullptr;std::size_t n=0;
        if(array.m_Kind!=VALUE_ARRAY||!Aurie::AurieSuccess(e.GetArraySize(array,n))||slot>=n||n>4096||
           !Aurie::AurieSuccess(e.GetArrayEntry(array,slot,v))||!v||
           (v->m_Kind!=VALUE_REAL&&v->m_Kind!=VALUE_INT32&&v->m_Kind!=VALUE_INT64)||
           !std::isfinite(v->ToDouble()))throw 1;
        return v;
    };
    auto column=[&](const char* name){return e.CallBuiltin("variable_global_get",{RValue(name)});};
    unsigned applied=0;
    for(const auto& item:current.market->news->items){
        if(companycharts::PublicTopic(item.id)!=companycharts::Topic::Split)continue;
        const auto slot=item.subject;
        if(slot>=previous.companies.size()||slot>=world.companies.size())continue;
        const auto& from=previous.companies[slot];
        const auto& to=world.companies[slot];
        if(from.issued==to.issued||from.generation!=to.generation||from.name!=to.name||
           from.liquidation==1||to.liquidation==1)continue;
        const auto date=std::floor(world.clock.nativeDate);
        const auto day=world.clock.year*10000u+world.clock.month*100u+world.clock.day;
        Fact fact{world.world,world.session,day*32ULL+slot,day,to.generation,from.issued,to.issued,
                  slot,item.id>=4161?1u:0u,static_cast<double>(item.factor)};
        if(!Validate(fact))throw 1;
        auto dates=column("company_split_day");
        const auto prior=cell(dates,slot)->ToDouble();
        if(prior==date)continue;
        Portfolio before;
        const auto base=writes.size();
        for(std::size_t k=0;k<FieldCount;++k){
            auto values=column(Fields[k]);
            before.values[k]=cell(values,slot)->ToDouble();
            writes.push_back({values,slot,before.values[k],0});
        }
        const auto plan=MakePlan(fact,before,[&](double v){return e.CallBuiltin("round",{RValue(v)}).ToDouble();});
        if(!plan)throw 1;
        for(std::size_t k=0;k<FieldCount;++k)writes[base+k].after=plan->after.values[k];
        writes.push_back({dates,slot,prior,date});
        ++applied;
    }
    if(!applied)return 0;
    for(auto& w:writes)if(cell(w.array,w.slot)->ToDouble()!=w.before)throw 1;
    std::size_t done=0;
    try{
        for(auto& w:writes){*cell(w.array,w.slot)=RValue(w.after);++done;}
        for(auto& w:writes)if(cell(w.array,w.slot)->ToDouble()!=w.after)throw 1;
    }catch(...){
        while(done){auto& w=writes[--done];*cell(w.array,w.slot)=RValue(w.before);}
        throw;
    }
    return applied;
}
}
