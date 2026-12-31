// The one page that the phone sees (remote.cpp hands it out). Nothing in it comes from elsewhere, it works without internet.
// SubtleCrypto needs https, so SHA-256 is written out here. What stands before the line "//--" has no page around it and can be checked alone.
extern const char* const remote_css;
extern const char* const remote_js;
extern const char* const remote_html;

const char* const remote_css = R"css(
:root{--b:#0d0f16;--c:#1a1d29;--d:#272b3b;--t:#f2f3f8;--m:#a0a5b8;--a:#8f9dff;--o:#10121c;--r:#ff7b7b}
@media(prefers-color-scheme:light){:root{--b:#eef0f6;--c:#fff;--d:#e2e5ef;--t:#171923;--m:#5f6578;--a:#4a5be0;--o:#fff;--r:#c93636}}
*{box-sizing:border-box;margin:0;-webkit-tap-highlight-color:transparent}
html{background:var(--b);color:var(--t);font:16px/1.4 system-ui,"Segoe UI",sans-serif;-webkit-text-size-adjust:100%}
body{max-width:520px;margin:0 auto;padding:14px 14px calc(24px + env(safe-area-inset-bottom));overscroll-behavior:none}
[hidden]{display:none!important}
header{display:flex;align-items:center;gap:10px;padding:2px 4px 12px}
header b{font-size:19px;flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
#dot{width:10px;height:10px;border-radius:5px;background:var(--m)}
#dot.on{background:#34c77b}
#dot.off{background:var(--r)}
section{background:var(--c);border-radius:22px;padding:16px;margin-bottom:12px}
button{font:inherit;color:var(--t);background:var(--d);border:0;border-radius:16px;min-height:52px;min-width:52px;padding:0 14px;touch-action:manipulation;user-select:none;-webkit-user-select:none;transition:transform .12s,background .12s}
button:active{transform:scale(.95)}
button:focus-visible,input:focus-visible{outline:2px solid var(--a);outline-offset:2px}
button.p{background:var(--a);color:var(--o)}
button.sure{background:var(--r);color:var(--b)}
svg{width:26px;height:26px;fill:currentColor;display:block;margin:auto}
#lang{min-height:40px;min-width:48px;border-radius:12px;font-size:14px}
.row{display:flex;gap:10px;direction:ltr}
.row>*{flex:1}
#title{font-weight:650;font-size:18px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
#artist{color:var(--m);min-height:22px;margin-bottom:12px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
#play{flex:1.5}
.vol{display:flex;align-items:center;gap:12px;direction:ltr}
.vol output{width:34px;text-align:right;color:var(--m);font-variant-numeric:tabular-nums}
input[type=range]{flex:1;width:100%;height:52px;accent-color:var(--a)}
#pad{height:min(42vh,320px);background:var(--d);border-radius:18px;touch-action:none;user-select:none;-webkit-user-select:none;display:flex;align-items:center;justify-content:center;color:var(--m);text-align:center;padding:20px;margin-bottom:10px;font-size:14px}
.type{display:flex;gap:10px;margin-top:10px}
input[type=text]{font:inherit;color:var(--t);background:var(--d);border:0;border-radius:16px;height:52px;padding:0 16px;flex:1;min-width:0;width:100%}
.keys{display:grid;grid-template-columns:repeat(4,1fr);gap:10px;direction:ltr}
.keys button{padding:0;font-size:15px}
.keys button.on{background:var(--a);color:var(--o)}
.pow{display:flex;gap:10px}
.pow button{flex:1;padding:6px;font-size:15px}
#say{text-align:center;padding:26px 18px}
#say h1{font-size:21px;margin-bottom:8px}
#say p{color:var(--m)}
#pin{direction:ltr;text-align:center;font-size:30px;letter-spacing:.35em;height:66px;margin:18px 0 12px;font-variant-numeric:tabular-nums}
#off{display:flex;align-items:center;gap:12px}
#off span{flex:1}
small{display:block;color:var(--m);font-size:12.5px;text-align:center;padding:4px 10px}
@media(prefers-reduced-motion:reduce){button{transition:none}button:active{transform:none}}
)css";

const char* const remote_html = R"html(
<header><i id="dot"></i><b id="pc"></b><button id="lang"></button></header>
<section id="say" aria-live="polite"><h1 id="h"></h1><p id="p"></p>
<form id="ask" hidden><input id="pin" type="text" inputmode="numeric" pattern="[0-9]*" maxlength="6" autocomplete="off" aria-labelledby="h"><button class="p" data-t="ok"></button></form></section>
<main id="main" hidden>
<section id="off" hidden><span id="offt" role="status"></span><button id="keep" data-t="keep"></button></section>
<section id="g1"><div id="title"></div><div id="artist"></div><div class="row">
<button id="prev" data-l="prev"><svg viewBox="0 0 24 24"><path d="M6 5h2.5v14H6zM20 5v14L9.5 12z"/></svg></button>
<button id="play" class="p" data-l="play"><svg viewBox="0 0 24 24"><path id="pp" d="M7 4.5v15L20 12z"/></svg></button>
<button id="next" data-l="next"><svg viewBox="0 0 24 24"><path d="M15.500 5H18v14h-2.500zM4 5v14l10.500-7z"/></svg></button></div></section>
<section id="g0"><div class="vol"><button id="mute" data-l="mute"><svg viewBox="0 0 24 24"><path d="M4 9v6h4l5 4.500v-15L8 9z"/><path id="wave" d="M15.500 8.200v7.600a4.200 4.200 0 0 0 0-7.600z"/></svg></button><input id="vol" type="range" min="0" max="100" data-l="vol"><output id="voln"></output></div></section>
<section id="g3"><div id="pad" data-t="pad"></div><div class="row"><button id="ml" data-t="left"></button><button id="mr" data-t="right"></button></div>
<form class="type" id="type"><input id="text" type="text" maxlength="200" autocomplete="off" data-h="type"><button data-t="send"></button><button type="button" id="back" data-l="back">&#9003;</button></form></section>
<section id="g2"><div class="keys"><button data-k="esc">Esc</button><button data-k="up" data-l="up">&#8593;</button><button data-k="f11">F11</button><button data-k="enter">Enter</button>
<button data-k="left" data-l="aleft">&#8592;</button><button data-k="down" data-l="down">&#8595;</button><button data-k="right" data-l="aright">&#8594;</button><button data-k="space" data-t="space"></button></div></section>
<section id="g4"><div class="pow"><button data-p="lock"></button><button data-p="sleep"></button><button data-p="off"></button></div></section>
<small id="foot" data-t="foot"></small>
</main>
)html";

const char* const remote_js = R"js(
'use strict';
const $=i=>document.getElementById(i),all=s=>document.querySelectorAll(s),enc=new TextEncoder,dec=new TextDecoder;
const K=Uint32Array.from('428a2f98 71374491 b5c0fbcf e9b5dba5 3956c25b 59f111f1 923f82a4 ab1c5ed5 d807aa98 12835b01 243185be 550c7dc3 72be5d74 80deb1fe 9bdc06a7 c19bf174 e49b69c1 efbe4786 0fc19dc6 240ca1cc 2de92c6f 4a7484aa 5cb0a9dc 76f988da 983e5152 a831c66d b00327c8 bf597fc7 c6e00bf3 d5a79147 06ca6351 14292967 27b70a85 2e1b2138 4d2c6dfc 53380d13 650a7354 766a0abb 81c2c92e 92722c85 a2bfe8a1 a81a664b c24b8b70 c76c51a3 d192e819 d6990624 f40e3585 106aa070 19a4c116 1e376c08 2748774c 34b0bcb5 391c0cb3 4ed8aa4a 5b9cca4f 682e6ff3 748f82ee 78a5636f 84c87814 8cc70208 90befffa a4506ceb bef9a3f7 c67178f2'.split(' ').map(x=>parseInt(x,16)));
function sha(m){
  const n=m.length,b=new Uint8Array((n+72)>>6<<6),v=new DataView(b.buffer),w=new Uint32Array(64);
  const h=Uint32Array.from([0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19]);
  b.set(m);b[n]=128;v.setUint32(b.length-4,n*8);
  const r=(x,k)=>x>>>k|x<<32-k;
  for(let p=0;p<b.length;p+=64){
    for(let i=0;i<16;i++)w[i]=v.getUint32(p+4*i);
    for(let i=16;i<64;i++){const x=w[i-15],y=w[i-2];w[i]=w[i-16]+(r(x,7)^r(x,18)^x>>>3)+w[i-7]+(r(y,17)^r(y,19)^y>>>10)}
    let [a,c,d,e,f,g,j,k]=h;
    for(let i=0;i<64;i++){
      const t=k+(r(f,6)^r(f,11)^r(f,25))+(f&g^~f&j)+K[i]+w[i]|0,u=(r(a,2)^r(a,13)^r(a,22))+(a&c^a&d^c&d)|0;
      k=j;j=g;g=f;f=e+t|0;e=d;d=c;c=a;a=t+u|0}
    [a,c,d,e,f,g,j,k].forEach((x,i)=>h[i]+=x)}
  const o=new Uint8Array(32),q=new DataView(o.buffer);h.forEach((x,i)=>q.setUint32(4*i,x));return o}
const cat=(a,b)=>{const o=new Uint8Array(a.length+b.length);o.set(a);o.set(b,a.length);return o};
const by=x=>typeof x=='string'?enc.encode(x):x;
function hmac(k,m){k=by(k);if(k.length>64)k=sha(k);const a=new Uint8Array(64).fill(54),b=new Uint8Array(64).fill(92);k.forEach((x,i)=>{a[i]^=x;b[i]^=x});return sha(cat(b,sha(cat(a,by(m)))))}
const hex=a=>Array.from(a,x=>x.toString(16).padStart(2,'0')).join('');
const unhex=s=>Uint8Array.from(s.match(/../g)||[],x=>parseInt(x,16));
const rnd=n=>hex(crypto.getRandomValues(new Uint8Array(n)));
function veil(k,what,m){const o=new Uint8Array(m.length);for(let i=0,s;i<m.length;i++){if(i%32==0)s=hmac(k,what+'|'+(i>>5));o[i]=m[i]^s[i%32]}return o}
const same=(a,b)=>{let d=a.length^b.length;for(let i=0;i<a.length;i++)d|=a.charCodeAt(i)^b.charCodeAt(i);return !d};
function pack(k,ses,id,n,salt,cmd){const d=hex(veil(hmac(k,'key'),'do|'+ses+'|'+n+'|'+salt,by(cmd)));return [id,ses,n,salt,d,hex(hmac(hmac(k,'mac'),['do',ses,id,n,salt,d].join('|')))].join(' ')}
function unpack(k,ses,id,n,salt,r){const [d,m]=r.split(' ');if(!m||!same(m,hex(hmac(hmac(k,'mac'),['re',ses,id,n,salt,d].join('|')))))return null;return dec.decode(veil(hmac(k,'key'),'re|'+ses+'|'+n+'|'+salt,unhex(d)))}
//--
const words={
en:{ok:'Connect',keep:'Keep it on',pad:'Touchpad. One finger moves, a tap clicks, two fingers scroll, two fingers tap for the right button.',left:'Left',right:'Right',send:'Send',type:'Type here',space:'Space',lock:'Lock',sleep:'Sleep',off:'Shut down',prev:'Previous song',play:'Play or pause',next:'Next song',mute:'Sound on or off',vol:'Volume',back:'Delete the last letter',up:'Up',down:'Down',aleft:'Left arrow',aright:'Right arrow',
foot:'Works only on this Wi-Fi, and only while the PC is not locked.',sure:'Tap again',none:'Nothing plays',offin:'The PC shuts down in ',s:' s',
ask:['Allow it on the PC','Barq on the PC asks whether this phone may be its remote.'],pin:['Type the PIN','The PC shows six digits now.'],wrong:['That was not the PIN','Look at the PC and try again.'],no:['The PC said no','Open "Phone as a remote" on the PC again and scan the new code.'],old:['Scan the code again','That code is used up or too old. The PC shows a new one.'],scan:['Scan the code on the PC','In Barq: settings, quick tools, phone as a remote. Then point the camera of this phone at the code.'],gone:['The PC does not answer','It is locked, asleep, or this phone is on another network. This page keeps trying.'],wait:['One moment','Looking for the PC.'],slow:['Too many tries','Wait a little, then try again.']},
ar:{ok:'اربط',keep:'خليه شغّال',pad:'لوحة لمس. إصبع بيحرّك، نقرة بتكبس، إصبعين للسكرول، ونقرة بإصبعين للزر اليمين.',left:'يسار',right:'يمين',send:'ابعت',type:'اكتب هون',space:'مسافة',lock:'قفل',sleep:'سكون',off:'إطفاء',prev:'الأغنية اللي قبلها',play:'تشغيل أو وقف',next:'الأغنية اللي بعدها',mute:'كتم الصوت أو تشغيله',vol:'مستوى الصوت',back:'امسح آخر حرف',up:'فوق',down:'تحت',aleft:'سهم يسار',aright:'سهم يمين',
foot:'بيشتغل بس على نفس الواي فاي، وبس والجهاز مش مقفول.',sure:'اكبس كمان مرة',none:'ما في إشي شغّال',offin:'الجهاز بينطفي بعد ',s:' ثانية',
ask:['وافق من الجهاز','برق على الجهاز بيسأل إذا هالموبايل مسموح يتحكم فيه.'],pin:['اكتب الرقم السري','الجهاز عارض ست أرقام هسا.'],wrong:['هاد مش الرقم','اطّلع على الجهاز وجرّب كمان مرة.'],no:['الجهاز رفض','افتح "الموبايل ريموت" على الجهاز كمان مرة وصوّر الرمز الجديد.'],old:['صوّر الرمز من جديد','هالرمز مستعمل أو قديم. الجهاز عارض واحد جديد.'],scan:['صوّر الرمز اللي على الجهاز','ببرق: الإعدادات، الأدوات السريعة، الموبايل ريموت. وبعدها وجّه كاميرا الموبايل على الرمز.'],gone:['الجهاز ما بيرد','يا مقفول، يا نايم، يا الموبايل على شبكة ثانية. الصفحة بتضل تحاول.'],wait:['لحظة','بدوّر على الجهاز.'],slow:['محاولات كثيرة','استنى شوي وجرّب كمان مرة.']}};
let lang=document.documentElement.lang,T,said='wait',st=null,me=null,ses='',n=0,busy=0,q=[],fails=0,armed='';
const store={get(k){try{return localStorage.getItem(k)}catch(e){return null}},set(k,v){try{v==null?localStorage.removeItem(k):localStorage.setItem(k,v)}catch(e){}}};
function say(k){said=k;$('say').hidden=!k;$('main').hidden=!!k;$('ask').hidden=k!='pin'&&k!='wrong';if(k){$('h').textContent=T[k][0];$('p').textContent=T[k][1]}$('dot').className=!k?'on':k=='gone'?'off':''}
function speak(l){lang=l in words?l:'en';T=words[lang];const d=document.documentElement;d.lang=lang;d.dir=lang=='ar'?'rtl':'ltr';
  all('[data-t]').forEach(e=>e.textContent=T[e.dataset.t]);all('[data-l]').forEach(e=>e.setAttribute('aria-label',T[e.dataset.l]));all('[data-h]').forEach(e=>e.placeholder=T[e.dataset.h]);
  $('lang').textContent=lang=='ar'?'EN':'عربي';power();say(said);if(st)show(st)}
async function post(p,b){const c=new AbortController,t=setTimeout(()=>c.abort(),4000);try{const r=await fetch(p,{method:'POST',body:b,headers:{'X-Barq':'1','Content-Type':'text/plain'},signal:c.signal,cache:'no-store',credentials:'omit'});return [r.status,await r.text()]}finally{clearTimeout(t)}}
async function hi(){const [c,t]=await post('/hi','');if(c==200&&/^[0-9a-f]{32}$/.test(t))ses=t;n=0}
async function call(cmd){
  for(let i=0;i<3;i++){
    if(!ses)await hi();
    const salt=rnd(8),k=unhex(me.k),s=ses,m=++n,[c,t]=await post('/do',pack(k,s,me.id,m,salt,cmd));
    if(c==200)return unpack(k,s,me.id,m,salt,t);
    if(c==409&&t=='s'){ses='';continue}
    if(c==409&&/^n \d{1,15}$/.test(t)){n=+t.slice(2);continue}
    if(c==403&&t=='who'){me=null;store.set('barq',null);say('scan');return null}
    if(c==429)await new Promise(r=>setTimeout(r,700));
    else if(c==403)throw 0}
  return null}
function put(c){if(!/^(mv|sc|st|cl|tx)$/.test(c[0]))setTimeout(()=>put(['st']),400);const l=q[q.length-1];if(l&&c[0]==l[0]&&(c[0]=='mv'||c[0]=='sc')){for(let i=1;i<c.length;i++)l[i]+=c[i]}else if(l&&c[0]=='vol'&&l[0]=='vol')l[1]=c[1];else if(q.length<40)q.push(c);pump()}
async function pump(){if(busy||!me)return;busy=1;
  try{while(q.length&&me){const c=q.shift(),r=await call(c[0]=='tx'?'tx '+c[1]:c.map(x=>typeof x=='number'?Math.round(x):x).join(' '));if(r!=null){fails=0;show(r)}}}
  catch(e){q=[];if(++fails>1&&me)say('gone')}busy=0}
function show(r){st=r;const l=r.split('\n'),[v,m,p,any,o,g,name]=l[0].split('|');if(said)say('');
  if(document.activeElement!=$('vol')||!drag)$('vol').value=v;$('voln').textContent=v;$('wave').style.display=m=='1'?'none':'';$('mute').className=m=='1'?'p':'';
  $('pp').setAttribute('d',p=='1'?'M6 5h4v14H6zM14 5h4v14h-4z':'M7 4.5v15L20 12z');$('title').textContent=any=='1'?l[1]:T.none;$('artist').textContent=any=='1'?l[2]:'';
  for(let i=0;i<5;i++)$('g'+i).hidden=!(g>>i&1);$('off').hidden=o=='0';$('offt').textContent=T.offin+o+T.s;$('pc').textContent=name}
function power(){all('[data-p]').forEach(b=>{const on=b.dataset.p==armed;b.textContent=on?T.sure:T[b.dataset.p];b.className=on?'sure':''})}
let drag=0,at=0,old=0;
const tap=(i,f)=>$(i).addEventListener('click',f);
tap('lang',()=>{speak(lang=='ar'?'en':'ar');store.set('lang',lang)});
tap('prev',()=>put(['prev']));tap('play',()=>put(['play']));tap('next',()=>put(['next']));tap('mute',()=>put(['mute']));tap('ml',()=>put(['cl','l']));tap('mr',()=>put(['cl','r']));tap('back',()=>put(['key','back']));tap('keep',()=>put(['on']));
$('vol').addEventListener('input',e=>{drag=1;$('voln').textContent=e.target.value;put(['vol',+e.target.value])});$('vol').addEventListener('change',()=>{drag=0});
all('[data-k]').forEach(b=>b.addEventListener('click',()=>put(['key',b.dataset.k])));
all('[data-p]').forEach(b=>b.addEventListener('click',()=>{const w=b.dataset.p;if(armed!=w){armed=w;clearTimeout(old);old=setTimeout(()=>{armed='';power()},3000)}else{armed='';put([w])}power()}));
$('type').addEventListener('submit',e=>{e.preventDefault();const t=$('text').value;if(t)put(['tx',t]);$('text').value=''});
{const pad=$('pad'),f=new Map;let moved=0,most=0,t0=0;
pad.addEventListener('pointerdown',e=>{pad.setPointerCapture(e.pointerId);if(!f.size)moved=0,most=0,t0=Date.now();f.set(e.pointerId,[e.clientX,e.clientY]);most=Math.max(most,f.size)});
pad.addEventListener('pointermove',e=>{const p=f.get(e.pointerId);if(!p)return;const x=e.clientX-p[0],y=e.clientY-p[1];p[0]=e.clientX;p[1]=e.clientY;moved+=Math.abs(x)+Math.abs(y);if(moved<6)return;if(f.size==1&&most==1){const k=1.3+Math.min(2,Math.hypot(x,y)/9);put(['mv',x*k,y*k])}else if(f.size>1)put(['sc',y*2])});
const up=e=>{if(!f.delete(e.pointerId)||f.size)return;if(e.type=='pointerup'&&moved<9&&Date.now()-t0<350)put(['cl',most>1?'r':'l'])};
pad.addEventListener('pointerup',up);pad.addEventListener('pointercancel',up)}
const nap=t=>new Promise(r=>setTimeout(r,t));
async function pair(secret){
  const nonce=rnd(16),ua=navigator.userAgent,name=/iPhone/.test(ua)?'iPhone':/iPad/.test(ua)?'iPad':(/Android[^;)]*; ([^;)]+)/.exec(ua)||[])[1]||(/Android/.test(ua)?'Android':'Phone'),nh=hex(enc.encode(name.replace(/ Build.*/,'').slice(0,24)));
  const mac=x=>hex(hmac(secret,x)),b=nonce+' '+nh+' '+mac('pair|'+nonce+'|'+nh);
  let form=0;
  $('ask').addEventListener('submit',async e=>{e.preventDefault();const p=$('pin').value.replace(/[٠-٩]/g,d=>d.charCodeAt(0)-1632).replace(/\D/g,'');if(p.length!=6||form)return;form=1;$('pin').value='';
    try{const [c,t]=await post('/pin',nonce+' '+mac('pin|'+nonce+'|'+p)),r=t.split(' ');
      if(c==200&&r.length==3&&same(r[2],mac('tokmac|'+nonce+'|'+p+'|'+r[0]+'|'+r[1]))){me={id:r[1],k:hex(sha(cat(enc.encode('barq remote|'),veil(hmac(secret,'tok|'+nonce+'|'+p),'tok',unhex(r[0])))))};store.set('barq',JSON.stringify(me));$('pin').blur();put(['st'])}
      else say(c==429?'slow':t=='wrong'?'wrong':'no')}catch(e){say('gone')}form=0});
  while(!me){try{const [c,t]=await post('/pair',b);if(me)break;if(c==200&&t=='ask')say('ask');else if(c==200&&t=='pin'){if(said!='pin'&&said!='wrong'){say('pin');$('pin').focus()}}else if(c==429){say('slow');return}else{say(t=='no'?'no':'old');return}}catch(e){say('gone')}await nap(1000)}}
(async()=>{
  speak(store.get('lang')||lang);
  const s=location.hash.slice(1);if(s)history.replaceState(null,'',location.pathname);
  try{me=JSON.parse(store.get('barq'));if(!/^[0-9a-f]{16}$/.test(me.id)||!/^[0-9a-f]{64}$/.test(me.k))me=null}catch(e){me=null}
  if(/^[0-9a-f]{32}$/.test(s)){me=null;await pair(s)}
  if(!me&&said=='wait')say('scan');
  put(['st']);
  setInterval(()=>{if(!document.hidden&&me&&!q.length)put(['st'])},2000);
  document.addEventListener('visibilitychange',()=>{if(!document.hidden&&me)put(['st'])});
  addEventListener('hashchange',()=>location.reload())})();
)js";
