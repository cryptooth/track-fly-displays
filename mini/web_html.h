// Web pages served by the device. Plain HTML/CSS/JS, no external files
// (the setup page must work offline on the device's own WiFi). The style sheet is written
// out in both pages: the ESP8266's GCC 10 does not take a multi-line raw string in a #define.
#pragma once



// ---------------- Setup page (device's own WiFi) ----------------
static const char SETUP_HTML[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>Track Fly mini setup</title>
<style>
:root{--bg:#18181a;--card:#212123;--line:#313134;--tx:#f2efea;--dim:#8e8b86;--or:#ff5a1f;--slot:#3a3a3d}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--tx);font:15px/1.45 ui-monospace,"SF Mono",Menlo,Consolas,monospace;display:flex;justify-content:center;padding:28px 16px}
main{width:100%;max-width:460px}
.mark{display:flex;gap:9px;align-items:flex-end;height:30px;margin-bottom:14px}
.mark i{width:11px;height:11px;border-radius:50%;background:var(--tx);opacity:.9}
.mark i:nth-child(1){opacity:.45}.mark i:nth-child(2){opacity:.6}.mark i:nth-child(3){opacity:.75}
.mark i.up{background:var(--or);transform:translateY(-15px);box-shadow:0 0 12px rgba(255,90,31,.7)}
.mark i.slot{background:var(--slot);opacity:1;position:absolute;margin-left:0}
h1{font-size:19px;font-weight:600;margin:0;letter-spacing:.02em}
.sub{color:var(--dim);font-size:12px;margin:2px 0 22px}
section{border-top:1px solid var(--line);padding:16px 0 6px}
h2{font-size:11px;font-weight:600;color:var(--dim);text-transform:uppercase;letter-spacing:.14em;margin:0 0 10px}
label{display:block;font-size:12px;color:var(--dim);margin:12px 0 5px}
input[type=text],input[type=password],select{width:100%;padding:10px 11px;border-radius:7px;border:1px solid var(--line);background:var(--card);color:var(--tx);font:inherit;font-size:15px}
input:focus,select:focus{outline:none;border-color:var(--or)}
.chk{display:flex;gap:9px;align-items:center;color:var(--tx);font-size:14px;margin-top:12px}
.chk input{accent-color:var(--or);width:17px;height:17px}
.seg{display:flex;gap:6px}.seg button{flex:1;margin:0;padding:9px 0;background:var(--card);border:1px solid var(--line);color:var(--dim);font-weight:500}
.seg button.on{border-color:var(--or);color:var(--tx)}
button{width:100%;margin-top:16px;padding:12px;border:0;border-radius:7px;background:var(--or);color:#18181a;font:inherit;font-weight:700;font-size:15px;cursor:pointer}
.savebar{position:sticky;bottom:0;background:var(--bg);padding:2px 0 12px;margin-top:8px;border-top:1px solid var(--line)}
button.ghost{background:transparent;border:1px solid var(--line);color:var(--tx);font-weight:500}
button.warn{background:transparent;border:1px solid #5a2c22;color:#ff9b80;font-weight:500}
.now{background:var(--card);border-radius:9px;padding:12px 13px;font-size:13px}
.now b{font-size:15px;display:block;color:var(--tx);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.now .k{color:var(--dim)}
.kv{display:grid;grid-template-columns:auto 1fr;gap:3px 12px;font-size:12px;margin-top:10px}
.kv span:nth-child(odd){color:var(--dim)}
.st{min-height:18px;font-size:12px;color:var(--or);margin-top:8px;text-align:center}
.net{display:flex;justify-content:space-between;padding:10px 11px;border:1px solid var(--line);border-radius:7px;margin-bottom:6px;cursor:pointer;background:var(--card)}
.net.sel{border-color:var(--or)}.net small{color:var(--dim)}
.hint{font-size:12px;color:var(--dim);margin:6px 0 0}
</style></head><body><main>
<div class=mark><i></i><i></i><i></i><i></i><i class=up></i><i></i><i></i></div>
<h1>Track Fly mini</h1><p class=sub>Setup &middot; v__FW__</p>
<section><h2>Home WiFi</h2>
<div id=nets><p class=hint>Scanning&hellip;</p></div>
<button class=ghost onclick=scan()>Scan again</button>
<label>Network name</label><input type=text id=ssid autocomplete=off>
<label>Password</label><input type=password id=pass>
</section>
<section><h2>Track Fly</h2>
<label>Address of the Mac running Track Fly</label><input type=text id=feed value="__FEED__">
<p class=hint>Shown in Track Fly's menu, e.g. http://192.168.1.20:8765</p>
<button onclick=save()>Save and connect</button><div class=st id=st></div>
</section></main>
<script>
const $=i=>document.getElementById(i);
async function scan(){
 $('nets').innerHTML='<p class=hint>Scanning&hellip;</p>';
 try{const r=await fetch('/scan');const l=await r.json();
  const seen={};$('nets').innerHTML='';
  l.sort((a,b)=>b.rssi-a.rssi).forEach(n=>{if(!n.ssid||seen[n.ssid])return;seen[n.ssid]=1;
   const d=document.createElement('div');d.className='net';
   d.innerHTML='<span></span><small>'+(n.lock?'locked ':'')+n.rssi+' dBm</small>';
   d.firstChild.textContent=n.ssid;
   d.onclick=()=>{document.querySelectorAll('.net').forEach(x=>x.classList.remove('sel'));d.classList.add('sel');$('ssid').value=n.ssid;$('pass').focus();};
   $('nets').appendChild(d);});
  if(!l.length)$('nets').innerHTML='<p class=hint>No networks found. Type the name below.</p>';
 }catch(e){$('nets').innerHTML='<p class=hint>Scan failed. Type the name below.</p>';}
}
async function save(){
 if(!$('ssid').value){$('st').textContent='Pick a network';return;}
 const b=new URLSearchParams({ssid:$('ssid').value,pass:$('pass').value,feed:$('feed').value});
 $('st').textContent='Saved. The device is connecting, watch its screen.';
 try{await fetch('/wifi',{method:'POST',body:b});}catch(e){}
}
scan();
</script></body></html>)HTML";

// ---------------- Control page (home network) ----------------
static const char CONTROL_HTML[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>Track Fly mini</title>
<style>
:root{--bg:#18181a;--card:#212123;--line:#313134;--tx:#f2efea;--dim:#8e8b86;--or:#ff5a1f;--slot:#3a3a3d}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--tx);font:15px/1.45 ui-monospace,"SF Mono",Menlo,Consolas,monospace;display:flex;justify-content:center;padding:28px 16px}
main{width:100%;max-width:460px}
.mark{display:flex;gap:9px;align-items:flex-end;height:30px;margin-bottom:14px}
.mark i{width:11px;height:11px;border-radius:50%;background:var(--tx);opacity:.9}
.mark i:nth-child(1){opacity:.45}.mark i:nth-child(2){opacity:.6}.mark i:nth-child(3){opacity:.75}
.mark i.up{background:var(--or);transform:translateY(-15px);box-shadow:0 0 12px rgba(255,90,31,.7)}
.mark i.slot{background:var(--slot);opacity:1;position:absolute;margin-left:0}
h1{font-size:19px;font-weight:600;margin:0;letter-spacing:.02em}
.sub{color:var(--dim);font-size:12px;margin:2px 0 22px}
section{border-top:1px solid var(--line);padding:16px 0 6px}
h2{font-size:11px;font-weight:600;color:var(--dim);text-transform:uppercase;letter-spacing:.14em;margin:0 0 10px}
label{display:block;font-size:12px;color:var(--dim);margin:12px 0 5px}
input[type=text],input[type=password],select{width:100%;padding:10px 11px;border-radius:7px;border:1px solid var(--line);background:var(--card);color:var(--tx);font:inherit;font-size:15px}
input:focus,select:focus{outline:none;border-color:var(--or)}
.chk{display:flex;gap:9px;align-items:center;color:var(--tx);font-size:14px;margin-top:12px}
.chk input{accent-color:var(--or);width:17px;height:17px}
.seg{display:flex;gap:6px}.seg button{flex:1;margin:0;padding:9px 0;background:var(--card);border:1px solid var(--line);color:var(--dim);font-weight:500}
.seg button.on{border-color:var(--or);color:var(--tx)}
button{width:100%;margin-top:16px;padding:12px;border:0;border-radius:7px;background:var(--or);color:#18181a;font:inherit;font-weight:700;font-size:15px;cursor:pointer}
.savebar{position:sticky;bottom:0;background:var(--bg);padding:2px 0 12px;margin-top:8px;border-top:1px solid var(--line)}
button.ghost{background:transparent;border:1px solid var(--line);color:var(--tx);font-weight:500}
button.warn{background:transparent;border:1px solid #5a2c22;color:#ff9b80;font-weight:500}
.now{background:var(--card);border-radius:9px;padding:12px 13px;font-size:13px}
.now b{font-size:15px;display:block;color:var(--tx);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.now .k{color:var(--dim)}
.kv{display:grid;grid-template-columns:auto 1fr;gap:3px 12px;font-size:12px;margin-top:10px}
.kv span:nth-child(odd){color:var(--dim)}
.st{min-height:18px;font-size:12px;color:var(--or);margin-top:8px;text-align:center}
.net{display:flex;justify-content:space-between;padding:10px 11px;border:1px solid var(--line);border-radius:7px;margin-bottom:6px;cursor:pointer;background:var(--card)}
.net.sel{border-color:var(--or)}.net small{color:var(--dim)}
.hint{font-size:12px;color:var(--dim);margin:6px 0 0}
</style></head><body><main>
<div class=mark><i></i><i></i><i></i><i></i><i class=up></i><i></i><i></i></div>
<h1>Track Fly mini</h1><p class=sub id=sub>&nbsp;</p>

<section><h2>Now</h2>
<div class=now><span class=k id=nst>&ndash;</span><b id=ntt>&nbsp;</b><span id=nar></span>
<div class=kv><span>wifi</span><span id=wifi></span><span>address</span><span id=addr></span></div></div>
</section>

<section><h2>Feed</h2>
<label>Primary Track Fly</label><select id=prim></select>
<label>Track Fly address</label><input type=text id=feed placeholder="http://192.168.1.20:8765">
<p class=hint id=primst></p>
<p class=hint>The display reads its primary Track Fly. While that one is off, another Track Fly on the network fills in, and the display goes back as soon as the primary is on again.</p>
<button type=button class=ghost id=scan>Search the network</button>
<label>Follow</label><select id=follow></select>
<p class=hint>Auto shows whatever is playing. Pick a Roon zone or a player to stick to it.</p>
</section>

<section><h2>Display</h2>
<label>Brightness</label><div class=seg id=bright></div>
<label>Text scroll speed</label><div class=seg id=speed></div>
<label>Show on screen</label>
<label class=chk><input type=checkbox data-bit=2> Source (top line)</label>
<label class=chk><input type=checkbox data-bit=128> Roon zone (top line)</label>
<label class=chk><input type=checkbox data-bit=64> Track position (3/12, playlist 14/52, tracks left)</label>
<label class=chk><input type=checkbox data-bit=1> Album (a line under the artist)</label>
<label class=chk><input type=checkbox data-bit=4> Progress dots</label>
<label class=chk><input type=checkbox data-bit=8> Elapsed / total time</label>
<label class=chk><input type=checkbox data-bit=32> Clock when nothing plays (off: the screen goes dark)</label>
<label class=chk><input type=checkbox id=mini> After 2 hours with nothing playing, a small drifting clock instead (kinder to the OLED)</label>
<p class=hint>Burn-in care: the clock moves a little every minute and dims after 10 minutes without music; a key or a track brings it back.</p>
<label class=chk><input type=checkbox id=flip> Upside down (mounted the other way round)</label>
<label class=chk><input type=checkbox id=night> Night mode</label>
<div class=seg style="align-items:center;margin-top:8px"><input type=time id=nfrom style="flex:1;padding:9px;border-radius:7px;border:1px solid var(--line);background:var(--card);color:var(--tx);font:inherit"><span style="color:var(--dim)">&ndash;</span><input type=time id=nto style="flex:1;padding:9px;border-radius:7px;border:1px solid var(--line);background:var(--card);color:var(--tx);font:inherit"></div>
<label>At night the screen</label><select id=nmode><option value=0>dims right down</option><option value=1>stays dark unless music plays</option></select>
<label>Time zone</label><select id=tz></select>
</section>

<section><h2>News</h2>
<label class=chk><input type=checkbox id=newson> Headlines glide along the bottom of the clock screen</label>
<label>RSS or Atom feed address</label><input type=text id=newsurl placeholder="https://feeds.bbci.co.uk/news/rss.xml">
<label>Headlines</label><select id=newsn><option>3</option><option>5</option><option>10</option><option>15</option><option>20</option><option>30</option></select>
<div class=st id=newsst style="text-align:left"></div>
<p class=hint>Track Fly reads the feed for the display (Track Fly 1.10.6 or Track Fly Server 1.2.6 and later).</p>
</section>

<section><h2>Device</h2>
<label>Display controller</label><select id=panel onchange="if(confirm('Change the display controller? The device restarts.'))fetch('/api/settings',{method:'POST',body:new URLSearchParams({panel:this.value})});else this.value=this.dataset.v"><option value=0>SSD1306 (most 0.96" modules)</option><option value=1>SH1106 (most 1.3" modules; pick it if the picture is shifted or has a stripe)</option></select>
<p class=hint>Wiring: OLED SDA D2, SCL D1, VCC 3V3. Keys to GND: D5 previous, D6 play/pause, D7 next, D3 info.</p>
<label>Name (opens as name.local)</label><input type=text id=name maxlength=31>
<label>New web password (blank keeps the current one, user is admin)</label><input type=password id=wpass maxlength=31>
<label class=chk><input type=checkbox id=nopass> Remove the password</label>
</section>

<section><h2>Firmware</h2>
<p class=hint>Running v<span id=fw></span>. <span id=upd></span></p>
<label class=chk><input type=checkbox id=autoupd onchange=saveAuto()> Install new versions by itself (from trackfly.stream, while nothing plays)</label>
<div class=seg><button class=ghost onclick=updCheck()>Check now</button><button class=ghost id=updnow onclick=updInstall() style="display:none">Install now</button></div>
<label>Or install a .bin file (from <a href="https://trackfly.stream/firmware/ssd1306/" target=_blank style="color:var(--or)">trackfly.stream/firmware/ssd1306</a>)</label><input type=file id=fwf accept=.bin style="color:var(--dim);font:inherit;font-size:13px">
<button class=ghost onclick=fwup()>Install file</button><div class=st id=fwst></div>
</section>

<section><h2>Reset</h2>
<button class=ghost onclick="act('/forget','Forget the WiFi network and restart in setup mode?')">Forget WiFi</button>
<button class=warn onclick="act('/factory','Erase every setting and restart?')">Factory reset</button>
</section>
<div class=savebar><button onclick=save()>Save settings</button><div class=st id=st></div></div></main>
<script>
const $=i=>document.getElementById(i);let BR=3,SP=1,first=true;
let FOUND=[],PRIMK=null,primTouched=false;
function primFill(j){const s=$('prim'),f=j.found||[],v=primTouched?s.value:(j.primary||'');s.innerHTML='';
 s.add(new Option('Not chosen (the Track Fly at the address below)',''));
 f.forEach(x=>s.add(new Option(x.name+' · '+x.url.replace('http://',''),x.name)));
 if(v&&!f.some(x=>x.name==v))s.add(new Option(v+' (not found now)',v));
 s.value=v;FOUND=f;}
function primShow(j){const k=JSON.stringify([j.found,j.primary]);if(k!=PRIMK){if(PRIMK===null&&!(j.found||[]).length)scan();PRIMK=k;primFill(j);}
 $('primst').textContent=j.searching?'Searching the network…':j.backup?'The primary is not found: '+j.backup+' fills in until it is back.':!j.primary?'No primary yet: the Track Fly at this address becomes it.':'';}
async function scan(){$('primst').textContent='Searching the network…';try{await fetch('/api/settings',{method:'POST',body:new URLSearchParams({search:1})});}catch(e){}}
$('scan').onclick=scan;
$('prim').onchange=()=>{primTouched=true;const x=FOUND.find(x=>x.name==$('prim').value);if(x)$('feed').value=x.url;};
$('feed').oninput=()=>{primTouched=true;const u=$('feed').value.trim().replace(/\/+$/,''),x=FOUND.find(x=>x.url==u||x.url=='http://'+u);$('prim').value=x?x.name:'';};
const m2t=m=>('0'+(m/60|0)).slice(-2)+':'+('0'+(m%60)).slice(-2);
const t2m=s=>{const a=(s||'0:0').split(':');return (+a[0])*60+(+a[1]);};
const BITS=[...document.querySelectorAll('[data-bit]')];
['Slow','Normal','Fast','Off'].forEach((t,i)=>{const b=document.createElement('button');b.textContent=t;b.onclick=()=>{SP=i;seg();};$('speed').appendChild(b);});
// Time zone: a region (POSIX TZ, daylight saving switches by itself) or a fixed UTC offset.
const TZR=[['Sydney, Melbourne, Canberra, Hobart','AEST-10AEDT,M10.1.0,M4.1.0/3',36000],['Brisbane','AEST-10',36000],
 ['Adelaide','ACST-9:30ACDT,M10.1.0,M4.1.0/3',34200],['Darwin','ACST-9:30',34200],['Perth','AWST-8',28800],
 ['Auckland, Wellington','NZST-12NZDT,M9.5.0,M4.1.0/3',43200],['Tokyo','JST-9',32400],['Seoul','KST-9',32400],
 ['Beijing, Shanghai, Hong Kong','CST-8',28800],['Singapore','<+08>-8',28800],['India','IST-5:30',19800],
 ['Dubai','<+04>-4',14400],['Moscow','MSK-3',10800],['Israel','IST-2IDT,M3.4.4/26,M10.5.0',7200],
 ['Athens, Helsinki, Kyiv, Bucharest','EET-2EEST,M3.5.0/3,M10.5.0/4',7200],
 ['Berlin, Paris, Rome, Madrid, Amsterdam','CET-1CEST,M3.5.0,M10.5.0/3',3600],['London, Dublin','GMT0BST,M3.5.0/1,M10.5.0',0],
 ['Lisbon','WET0WEST,M3.5.0/1,M10.5.0',0],['São Paulo','<-03>3',-10800],['Newfoundland','NST3:30NDT,M3.2.0,M11.1.0',-12600],
 ['Atlantic (Halifax)','AST4ADT,M3.2.0,M11.1.0',-14400],['US Eastern (New York, Toronto)','EST5EDT,M3.2.0,M11.1.0',-18000],
 ['US Central (Chicago)','CST6CDT,M3.2.0,M11.1.0',-21600],['Mexico City','CST6',-21600],['US Mountain (Denver)','MST7MDT,M3.2.0,M11.1.0',-25200],
 ['Arizona','MST7',-25200],['US Pacific (Los Angeles, Vancouver)','PST8PDT,M3.2.0,M11.1.0',-28800],
 ['Alaska','AKST9AKDT,M3.2.0,M11.1.0',-32400],['Hawaii','HST10',-36000]];
const TZO=[-570,-210,210,270,330,345,390,525,570,630,765];
for(let h=-12;h<=14;h++)TZO.push(h*60);
TZO.sort((a,b)=>a-b);
const tzLabel=s=>{const a=Math.abs(s)/60;return 'UTC'+(s<0?'-':'+')+(a/60|0)+(a%60?':'+('0'+a%60).slice(-2):'')+(s==10800?' Türkiye':'');};
let TZ0=10800;
{const g1=document.createElement('optgroup'),g2=document.createElement('optgroup');
 g1.label='Region (daylight saving by itself)';g2.label='Fixed UTC offset';
 TZR.forEach(([l,p])=>g1.appendChild(new Option(l,'p:'+p)));TZO.forEach(m=>g2.appendChild(new Option(tzLabel(m*60),'o:'+m*60)));
 $('tz').append(g1,g2);}
function tzShow(j){TZ0=j.tz;const v=j.tzp?'p:'+j.tzp:'o:'+j.tz;$('tz').value=v;
 if($('tz').value!=v){$('tz').prepend(new Option(j.tzp||tzLabel(j.tz),v));$('tz').value=v;}}
function tzOut(){const v=$('tz').value,r=TZR.find(r=>'p:'+r[1]==v);
 return v[0]=='o'?{tz:v.slice(2),tzp:''}:{tz:r?r[2]:TZ0,tzp:v.slice(2)};}
['Low','Medium','High','Max'].forEach((t,i)=>{const b=document.createElement('button');b.textContent=t;b.onclick=()=>{BR=i;seg();};$('bright').appendChild(b);});
function seg(){[...$('bright').children].forEach((b,i)=>b.classList.toggle('on',i==BR));[...$('speed').children].forEach((b,i)=>b.classList.toggle('on',i==SP));}
const ST={playing:'playing',paused:'paused',stopped:'stopped',not_running:'player closed'};
async function poll(){
 try{const j=await (await fetch('/api/state')).json();
  $('sub').textContent='v'+j.fw+' · '+j.name+'.local · '+Math.round(j.heap/1024)+' KB free';$('fw').textContent=j.fw;
  $('newsst').textContent=j.newsOn?(j.newsStatus||''):'';
  const n=j.now;$('nst').textContent=n.reachable?(ST[n.state]||n.state||'–')+(n.source?' · '+n.source:'')+(n.zone?' · '+n.zone:''):'Track Fly not reachable';
  $('ntt').textContent=n.title||n.text||' ';$('nar').textContent=n.artist||'';
  $('wifi').textContent=j.ssid+' · '+j.rssi+' dBm';$('addr').textContent=j.ip;
  $('upd').textContent=j.updStatus||'';const nw=j.latest&&j.latest!=j.fw&&/available/.test(j.updStatus);$('updnow').style.display=nw?'':'none';if(nw)$('updnow').textContent='Install '+j.latest;
  primShow(j);
  if(first){first=false;$('newson').checked=j.newsOn;$('newsurl').value=j.newsUrl||'';$('newsn').value=String(j.newsN||10);if(![...$('newsn').options].some(o=>o.selected))$('newsn').add(new Option(j.newsN,j.newsN,true,true));
   $('feed').value=j.feed;$('name').value=j.name;$('flip').checked=j.flip;$('autoupd').checked=j.autoUpdate;$('panel').value=String(j.panel||0);$('panel').dataset.v=String(j.panel||0);$('night').checked=j.night;$('nfrom').value=m2t(j.nightFrom);$('nto').value=m2t(j.nightTo);$('nmode').value=j.nightMode;$('mini').checked=j.miniClock;
   tzShow(j);BR=j.bright;SP=j.speed;seg();
   BITS.forEach(c=>c.checked=(j.show&+c.dataset.bit)!=0);
   const s=$('follow');s.add(new Option('Auto (whatever is playing)','|'));
   (j.targets||[]).forEach(t=>s.add(new Option(t.label,t.source+'|'+t.zone)));
   const cur=j.source+'|'+j.zone;
   if(![...s.options].some(o=>o.value==cur))s.add(new Option((j.zone?'Roon · '+j.zone:j.source)+' (not seen now)',cur));
   s.value=cur;
   $('wpass').placeholder=j.hasPass?'••••••':'no password set';}
 }catch(e){$('nst').textContent=first?'Device not reachable':'Page error: '+e.message;}
}
async function save(){
 const fv=$('follow').value.split('|');
 const b=new URLSearchParams({feed:$('feed').value,primary:$('prim').value,source:fv[0],zone:fv.slice(1).join('|'),
  bright:BR,speed:SP,show:BITS.reduce((m,c)=>c.checked?m|+c.dataset.bit:m,0xFF00&~16),flip:$('flip').checked?1:0,autoUpdate:$('autoupd').checked?1:0,night:$('night').checked?1:0,nightFrom:t2m($('nfrom').value),nightTo:t2m($('nto').value),nightMode:$('nmode').value,...tzOut(),name:$('name').value,newsOn:$('newson').checked?1:0,newsUrl:$('newsurl').value,newsN:$('newsn').value,miniClock:$('mini').checked?1:0});
 if($('wpass').value)b.append('wpass',$('wpass').value);
 if($('nopass').checked)b.append('nopass','1');
 $('st').textContent='Saving…';
 try{const r=await fetch('/api/settings',{method:'POST',body:b});$('st').textContent=r.ok?'Saved':'Error: '+await r.text();
  $('wpass').value='';$('nopass').checked=false;}catch(e){$('st').textContent='Connection error';}
}
function fwup(){
 const f=$('fwf').files[0],st=$('fwst');
 if(!f){st.textContent='Choose a .bin file first';return;}
 if(!confirm('Install '+f.name+'? The device restarts afterwards.'))return;
 const fd=new FormData();fd.append('fw',f,f.name);const x=new XMLHttpRequest();x.open('POST','/update');
 x.upload.onprogress=e=>{if(e.lengthComputable)st.textContent='Uploading '+Math.round(e.loaded*100/e.total)+'%';};
 x.onload=()=>{if(x.status==200){st.textContent='Done. Restarting, this page reloads in 15 s';setTimeout(()=>location.reload(),15000);}else st.textContent='Failed: '+x.responseText;};
 x.onerror=()=>{st.textContent='Connection lost. If it reached 100%, wait and reload.';};
 st.textContent='Starting…';x.send(fd);
}
async function saveAuto(){try{await fetch('/api/settings',{method:'POST',body:new URLSearchParams({autoUpdate:$('autoupd').checked?1:0})});}catch(e){}}
async function updCheck(){$('fwst').textContent='Checking…';try{await fetch('/api/update-check',{method:'POST'});}catch(e){}setTimeout(()=>{$('fwst').textContent='';poll();},4000);}
async function updInstall(){if(!confirm('Install '+$('updnow').textContent.slice(8)+'? The device restarts afterwards.'))return;$('fwst').textContent='Installing, watch the screen. This page reloads in 60 s';try{await fetch('/api/update-install',{method:'POST'});}catch(e){}setTimeout(()=>location.reload(),60000);}
async function act(u,q){if(!confirm(q))return;$('st').textContent='Restarting…';try{await fetch(u,{method:'POST'});}catch(e){}}
poll();setInterval(poll,3000);
</script></body></html>)HTML";
