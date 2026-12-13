// Immutable ce326f5 source contract plus explicit IPO invitation composition.
// The prior118495-byte baseline predated fishing/OK changes and no longer
// matched HEAD. ce326f5 bytes were independently read from Git and match the
// actual installed FF3653... Meow. No baselines come from the source under test.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const root=path.resolve(__dirname,'../../..'),bytes=fs.readFileSync(path.join(root,'mods/stonks_multiplayer.meow')),source=bytes.toString('utf8').replace(/\r\n/g,'\n');
let checks=0;function ensure(v,label){checks++;if(!v)throw Error(label);}
const sha=s=>crypto.createHash('sha256').update(s).digest('hex');
function between(start,end){const a=source.indexOf(start);ensure(a>=0,'Missing '+start);const b=source.indexOf(end,a+start.length);ensure(b>=0,'Missing '+end);return source.slice(a,b);}
const expected={classifier:'fd0e5dc2e217978d42e7b108af198a28a0fde0b5ffac3004548c1255c5b2d723',annual:'b9261aa493dcc35c9cb506575c3f144ebc8f18bd93f324b8726e4d17506526e0',action:'c654461c9923eb74e02139d5ec5196e2cd18604fda8e383d4706a243e2174d2e',conversion:'1df875edcea44530e2cd05b9bfa0ea88b375c62496202d9d1b980c0598d861ea',policy:'1773247e1f99e1ea5db3b205c60930c0b8653a22ce6ea728e417f8edabba3073'};
ensure(sha(between('classify_host_notice = fun (popup)','\nupdate_legacy_news_dim_policy ='))===expected.classifier,'Existing family eligibility changed');
ensure(sha(between('news_native_colour_text = fun (text)','classify_host_notice = fun ('))===expected.annual,'Existing annual/fishing/OK helpers changed');
ensure(sha(between('run_news_action = fun (notice, answer)','\nexpire_news_notice ='))===expected.action,'Original answer binding/dispatch/acknowledgement changed');
let conversion=between('replace_host_information_notices = fun ()','\nrun_news_action =');
function once(from,to){ensure(conversion.split(from).length===2,'Missing/duplicated IPO addition '+from.trim());conversion=conversion.replace(from,to);}
once('  news_development_bind_share_introduction()\n','');
once('    let candidate = classify_native_notice(popup)\n','    let candidate = classify_host_notice(popup)\n');
once('    if (ready and is_undefined(candidate)) {\n      report_unconverted_news_choice(popup)\n    }\n','');
once('        native_ipo: variable_struct_exists(candidate, "native_ipo") and candidate.native_ipo,\n','');
once('        ipo_quote: undefined,\n','');
once('        native_share_introduction: variable_struct_exists(candidate, "native_share_introduction") and candidate.native_share_introduction,\n','');
once('        introduction_quote: undefined,\n','');
once('      if (notice.native_ipo) {\n        -- Original create_question2 uses literal zero for no answer binding.\n        notice.answer_bind = undefined\n        notice.ipo_quote = candidate.ipo_quote\n        if (!news_ipo_valid(notice)) {\n          notice.state = "unavailable"\n          notice.result_note = "This IPO offer is no longer available."\n        }\n        write_probe("news IPO invitation converted state=" + notice.state + " native_purchase_executed=0")\n      }\n','');
once('      if (notice.native_share_introduction) {\n        notice.category = "Phone Calls"\n        notice.introduction_quote = candidate.introduction_quote\n        write_probe("news share introduction converted native_purchase_executed=0")\n      }\n','');
ensure(sha(conversion)===expected.conversion,'Original conversion/readiness/argument/cleanup/duration changed');
const policy=between('update_legacy_news_dim_policy = fun ()','\nreplace_host_information_notices =').replaceAll('classify_native_notice(popup)','classify_host_notice(popup)');
ensure(sha(policy)===expected.policy,'Original non-destructive dim predicate changed');
const eligibility=between('news_ipo_terms = fun ()','news_native_colour_text = fun (text)');
ensure(!/instance_destroy\(|script_execute|variable_(?:instance|global)_set\(|event_perform\(/.test(eligibility),'IPO eligibility cannot perform effects');
ensure(source.includes('mp_legacy_dim_policy: fun () {\n    update_legacy_news_dim_policy()\n  },'),'Native dim callback missing');
const stack=[];let quote='',comment=false,escape=false;
for(let i=0;i<source.length;i++){const c=source[i],n=source[i+1];if(comment){if(c==='\n')comment=false;continue;}if(quote){if(escape)escape=false;else if(c==='\\')escape=true;else if(c===quote)quote='';continue;}if(c==='-'&&n==='-'){comment=true;i++;continue;}if(c==='"'||c==="'"){quote=c;continue;}if('({['.includes(c))stack.push(c);else if(')}]'.includes(c))ensure(stack.pop()===({')':'(',']':'[','}':'{'})[c],'Unbalanced delimiters');}
ensure(!quote&&!stack.length,'Unclosed string/delimiter');
const result={status:'PASS',checks,sourceBytes:bytes.length,baselineCommit:'ce326f5',baselineSourceSha256:'ff365399d9a10e2c2821f079c1770c8b5a029d067fdc0faf9938bec4d55cc137',scope:'Immutable existing-family source equivalence, explicit IPO composition and lexical checks only',nativeCatspeakCompile:false,nativeGameCalled:false};
fs.mkdirSync(path.join(__dirname,'../build'),{recursive:true});fs.writeFileSync(path.join(__dirname,'../build/popup-classifier-results.json'),JSON.stringify(result,null,2)+'\n');console.log(JSON.stringify(result));
