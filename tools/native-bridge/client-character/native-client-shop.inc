// Included in NativeClientProperties::Impl. Copy only native numeric order data.
// The confirmation window can disappear before the host replies.
 static constexpr unsigned Car=3,Painting=4,Basket=5;
 struct ShopOrder {
  Key order{},quote{};
  pc::ShopMask mask=0;
  unsigned script=0,slot=0;
  double minimumCash=0;
  std::vector<std::pair<unsigned,double>> rows;
  std::uint64_t wire=0;
  bool finishing=false;
  bool saveRequired=false;
  Key checkpoint{};
  bool restoring=false;
  pc::ShopMask acquired=0;
 };
 std::optional<ShopOrder> shop;
 std::int64_t shopDialog=-1;
 std::optional<pc::Facilities> dialogTerms;
 std::uint64_t dialogCar=0;
 double dialogCash=0;
 pc::ShopMask nestedArt=0;

 // Save the last order with the native assets. Only one checkout may be
 // outstanding, so a matching ID proves which slots actually reached disk.
 void RestoreShop(const clientcharacter::LocalCharacter& c){
  if(!callbacks.verifiedRestore||!callbacks.verifiedRestore(c))return;
  Need(Exists("stonks_mp_shop_receipt"));
  const auto saved=Get("stonks_mp_shop_receipt");Need(saved.m_Kind==VALUE_STRING);
  const auto value=saved.ToString();
  ShopOrder p;p.restoring=true;p.finishing=true;
  if(!value.empty()){
   Need(value.size()<=160&&value.starts_with(prefix)&&value.size()>prefix.size()+33&&value[prefix.size()+32]==':');
   p.order=ParseKey(value.substr(prefix.size(),32));Need(Nonzero(p.order));
   const auto end=value.data()+value.size();
   const auto parsed=std::from_chars(value.data()+prefix.size()+33,end,p.acquired);
   Need(parsed.ec==std::errc{}&&parsed.ptr==end&&p.acquired&&!(p.acquired>>44));
  }
  shop=std::move(p);
 }

 void ObserveShopDialog(){
  try{
   auto id=BuyDialog("buycar");
   const bool car=id>=0;
   if(!car)id=BuyDialog("art_market_buy_all_do");
   if(id==shopDialog)return;
   shopDialog=id;dialogTerms.reset();
   if(id<0)return;
   if(car)dialogCar=Integer(Get("buyedcar"));
   dialogCash=Number(Get("money"));
   const char* part="dialog";
   dialogTerms=pc::CaptureFacilities(*engine,thread,part);
  }catch(...){dialogTerms.reset();}
 }
 static pc::ShopMask ArtBit(std::uint64_t slot){
  Need(slot<20);return pc::ShopMask{1}<<(24+slot);
 }
 RValue& Cell(RValue& array,unsigned index){
  RValue* cell=nullptr;
  Need(array.m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArrayEntry(array,index,cell))&&cell);
  return *cell;
 }
 void BeginShop(unsigned script,int count,RValue** args){
  Need(!fault&&Current()&&!shop&&!purchase&&releases.empty()&&recoveries.empty());
  ShopOrder p;p.order=Random();p.script=script;
  const auto cash=Number(Get("money"));
  const auto& world=character->affinity.remoteWorld;
  const char* part="shop";
  const auto local=pc::CaptureFacilities(*engine,thread,part);
  Need(local.has_value());
  if(script==Car){
   Need(!count&&dialogCar<24&&Integer(Get("buyedcar"))==dialogCar);
   p.slot=static_cast<unsigned>(dialogCar);p.mask=pc::ShopMask{1}<<p.slot;
   // The game already checked affordability before opening this question.
   // Allow ordinary expenses while it is open if there is still enough
   // for the listing rounded up to the next ¥10,000.
   const auto& car=local->cars[p.slot];
   const auto ceiling=std::ceil(local->carPrice*car.price*car.condition/10000.0)*10000.0;
   p.minimumCash=std::min(dialogCash,ceiling);
  }else{
   Need(count==1&&Memory(args,sizeof(*args))&&Memory(args[0],sizeof(RValue)));
   if(script==Painting){
    const auto slot=Integer(*args[0]);p.mask=ArtBit(slot);p.slot=static_cast<unsigned>(slot);
    p.minimumCash=std::min(cash,local->art[p.slot].price);
   }else{
    std::size_t size=0;
    Need(args[0]->m_Kind==VALUE_ARRAY&&AurieSuccess(engine->GetArraySize(*args[0],size))&&size&&size<=20);
    double total=0;
    for(unsigned j=0;j<size;++j){
     auto& row=Cell(*args[0],j);std::size_t columns=0;
     Need(AurieSuccess(engine->GetArraySize(row,columns))&&columns==2);
     const auto slot=Integer(Cell(row,0));const auto bit=ArtBit(slot);
     const auto cost=Number(Cell(row,1));Need(!(p.mask&bit)&&cost>0);
     p.mask|=bit;p.rows.emplace_back(static_cast<unsigned>(slot),cost);total+=cost;
    }
    p.minimumCash=total;
   }
  }
  const auto quoteKey=pc::ShopQuote(world,*local,p.mask);Need(quoteKey.has_value());p.quote=*quoteKey;
  if(script!=Painting){
   Need(dialogTerms&&shopDialog>=0&&BuyDialog(script==Car?"buycar":"art_market_buy_all_do")==shopDialog);
   Need(pc::ShopQuote(world,*dialogTerms,p.mask)==p.quote);
   dialogTerms.reset();
  }
  Need(cash>=p.minimumCash);
  shop=std::move(p);
 }
 template<unsigned I>static RValue& Shop(CInstance* self,CInstance* other,RValue& out,int count,RValue** args){
  auto* s=static_cast<Impl*>(Active.load());if(!s||!s->originals[I])std::terminate();
  if(!s->enabled||GetCurrentThreadId()!=s->thread||s->session->Hosting()||
     !s->session->GetJoinBootstrap()||s->NativeOpening())
   return s->originals[I](self,other,out,count,args);
  // Native Buy all calls art_market_buy for each selected item. Only the
  // reserved entries may pass through, once per entry.
  if(I==Painting&&s->nestedArt){
   try{
    Need(count==1&&args&&args[0]);
    const auto bit=ArtBit(Integer(*args[0]));Need((s->nestedArt&bit)!=0);
    s->nestedArt&=~bit;
    return s->originals[I](self,other,out,count,args);
   }catch(...){out=RValue(false);return out;}
  }
  if constexpr(I==Painting)out=RValue(false);
  else if constexpr(I==Basket)out=RValue(0.0);
  else out=RValue();
  try{s->BeginShop(I,count,args);}
  catch(...){
   s->Log("shop_selection_rejected native_effect=0");
   try{s->Status("Check the current listing and try again.");}catch(...){}
  }
  return out;
 }
 void ApplyShop(ShopOrder& p){
  // Never invoke the original again after an uncertain outcome.
  const char* part="local";
  const auto local=pc::CaptureFacilities(*engine,thread,part);
  const auto& world=character->affinity.remoteWorld;
  auto* owner=Instance(character->controller);
  if(local&&owner&&Quiet()&&pc::ShopQuote(world,*local,p.mask)==p.quote&&Number(Get("money"))>=p.minimumCash){
   RValue out;
   if(p.script==Car){
    const auto old=Get("buyedcar");
    Set("buyedcar",RValue(static_cast<double>(p.slot)));
    originals[Car](owner,owner,out,0,nullptr);
    Set("buyedcar",old);
   }else if(p.script==Painting){
    RValue index(static_cast<double>(p.slot));RValue* args[]={&index};
    originals[Painting](owner,owner,out,1,args);
   }else{
    auto rows=engine->CallBuiltin("array_create",{RValue(static_cast<double>(p.rows.size())),RValue(0.0)});
    for(unsigned j=0;j<p.rows.size();++j){
     auto row=engine->CallBuiltin("array_create",{RValue(2.0),RValue(0.0)});
     Cell(row,0)=RValue(static_cast<double>(p.rows[j].first));Cell(row,1)=RValue(p.rows[j].second);
     Cell(rows,j)=row;
    }
    RValue* args[]={&rows};
    nestedArt=p.mask;
    originals[Basket](owner,owner,out,1,args);
    nestedArt=0;
   }
   const auto after=pc::CaptureFacilities(*engine,thread,part);Need(after.has_value());
   for(unsigned i=0;i<44;++i){
    const auto bit=pc::ShopMask{1}<<i;
    if((p.mask&bit)&&(i<24?after->cars[i].sold:!after->art[i-24].available))p.acquired|=bit;
   }
   if(p.acquired){
    const auto receipt=prefix+pc::KeyHex(p.order)+":"+std::to_string(p.acquired);
    Need(receipt.size()<=160);
    Set("stonks_mp_shop_receipt",RValue(receipt));
    Need(Get("stonks_mp_shop_receipt").ToString()==receipt);
    p.saveRequired=true;
   }
   Log("shop_native script="+std::to_string(p.script)+" applied="+std::to_string(p.acquired!=0));
  }else Status("The offer changed. Check the current listing.");
  p.finishing=true;
 }
 void PollShop(){
  auto& p=*shop;
  const auto id=Nonzero(p.order)?pc::KeyHex(p.order):std::string{};
  if(p.wire){
   const auto result=session->TakeNativeActionResultFor(p.wire);
   if(!result)return;
   p.wire=0;Need(Current()&&Same(character->affinity,result->source));
   const bool receipt=result->delivery==game::NativeActionDelivery::Receipt;
   if(p.finishing){
    if(!receipt||result->json!="{\"finished\":\""+pc::KeyHex(p.order)+"\"}")return;
    if(p.restoring)Log("shop_restore acknowledged saved_purchase="+std::to_string(p.acquired!=0)+" native_replay=0");
    shop.reset();refreshShop=retryFacilities=0;return;
   }
   if(!receipt||result->json!="{\"held\":\""+id+"\"}"){
    if(receipt&&clientcustody::ReadError(result->json)){
     shop.reset();refreshShop=retryFacilities=0;
     Log("shop_hold_denied native_effect=0");Status("That offer is unavailable.");return;
    }
    // A lost grant may have created a hold. Explicitly release it.
    p.finishing=true;
   }else ApplyShop(p);
  }
  if(p.saveRequired){
   // The host still excludes competing orders until the buyer's actual
   // native inventory and wallet have reached the character checkpoint.
   Need(callbacks.beginCheckpoint&&callbacks.checkpointCommitted);
   if(!Nonzero(p.checkpoint)){
    const auto generation=callbacks.beginCheckpoint(*character);
    if(!generation)return;
    Need(Nonzero(*generation));p.checkpoint=*generation;
   }
   if(!callbacks.checkpointCommitted(*character,p.checkpoint))return;
   p.saveRequired=false;
   Log("shop_checkpoint_committed native_replay=0");
  }
  std::string request=p.restoring?"{\"kind\":\"facility_restore\"":
    p.finishing?"{\"kind\":\"facility_settle\"":"{\"kind\":\"facility_reserve\"";
  request+=",\"incarnation\":"+std::to_string(character->affinity.incarnation)+",\"order\":\""+id+"\"";
  if(p.finishing){
   request+=",\"mask\":"+std::to_string(p.acquired);
  }else request+=",\"mask\":"+std::to_string(p.mask)+",\"quote\":\""+pc::KeyHex(p.quote)+"\"";
  if(const auto wire=session->SubmitNativeAction(request+"}"))p.wire=*wire;
 }
