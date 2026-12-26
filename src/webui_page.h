// Page de la Web UI (servie telle quelle par webui.cpp), au style du design system M5Dial Fluid : elle prend l'accent
// choisi pour l'écran (aperçu en direct dans la liste Accent). Police Manrope chargée sans bloquer l'affichage (si le
// téléphone n'a pas de données, police du système).
#pragma once
#include <pgmspace.h>

static const char WEBUI_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>M5Dial</title>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Manrope:wght@500..800&display=swap" media="print" onload="this.media='all'">
<style>
:root{color-scheme:dark;--g:#0b0b0f;--s1:#17171d;--s2:#23232b;--ln:#2e2e38;--ink:#f5f5f7;--i2:#b3b3be;--i3:#8a8a97;--on:#0b0b0f;--a:#ff7a45;--b:#ff2e7e;--gr:linear-gradient(135deg,var(--a),var(--b))}
*{box-sizing:border-box}body{margin:0;color:var(--ink);font:500 16px/1.45 Manrope,system-ui,-apple-system,sans-serif;background:var(--g) radial-gradient(130% 50% at 50% -10%,color-mix(in srgb,var(--b) 24%,transparent),transparent 75%) no-repeat}
main{max-width:560px;margin:0 auto;padding:20px 16px 32px}header{display:flex;align-items:center;gap:16px;margin:8px 0 14px}
header svg{width:64px;height:64px;flex:none}h1{font-size:30px;font-weight:800;letter-spacing:-.03em;margin:0;line-height:1.1}
h2,.cap{font-size:12px;font-weight:700;letter-spacing:.14em;text-transform:uppercase;color:var(--i3);margin:0 0 6px}
#fw{display:inline-block;margin:4px 0 0;padding:2px 10px;border-radius:99px;background:var(--s2);border:1px solid var(--ln);font-size:12px;font-weight:700;color:var(--i2)}
#fw:empty{display:none}#msg{min-height:22px;margin:0 0 4px;color:var(--a);font-weight:600}
section{background:var(--s1);border:1px solid var(--ln);border-radius:24px;padding:16px 18px;margin:12px 0}
label{display:flex;justify-content:space-between;align-items:center;gap:12px;padding:8px 0;border-bottom:1px solid var(--ln)}
label:last-child{border-bottom:0}select,input{font:inherit;font-weight:600;color:var(--ink);background:var(--s2);border:1px solid var(--ln);border-radius:99px;padding:7px 14px;min-height:40px;max-width:60%}
input[type=range]{padding:0;background:none;border:0;width:55%;accent-color:var(--a)}input[type=checkbox]{accent-color:var(--a);width:22px;height:22px}
button{font:inherit;font-weight:700;border:0;border-radius:99px;padding:10px 20px;min-height:44px;background:var(--gr);color:var(--on);cursor:pointer}
button.ghost{background:var(--s2);color:var(--ink);border:1px solid var(--ln);padding:8px 16px}button:disabled{opacity:.35;cursor:default}
button:focus-visible,select:focus-visible,input:focus-visible{outline:2px solid var(--a);outline-offset:2px}
.row{display:flex;flex-wrap:wrap;gap:10px;margin-top:12px;align-items:center}.muted{color:var(--i3);font-size:14px;margin:0 0 6px}
.dev{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:6px 0;font-weight:600}
progress{width:100%;height:6px;border:0;border-radius:99px;overflow:hidden;appearance:none;background:var(--s2)}
progress::-webkit-progress-bar{background:var(--s2)}progress::-webkit-progress-value{background:var(--gr)}progress::-moz-progress-bar{background:var(--gr)}
input[type=file]{max-width:100%;border:0;background:none;padding:0;color:var(--i2);font-size:14px}
input[type=file]::file-selector-button{font:inherit;font-weight:700;color:var(--ink);background:var(--s2);border:1px solid var(--ln);border-radius:99px;padding:7px 14px;margin-right:10px}
#done{width:100%}
</style></head><body><main>
<header><svg viewBox="0 0 240 240" aria-hidden="true"><defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="var(--a)"/><stop offset="1" stop-color="var(--b)"/></linearGradient></defs>
<circle cx="120" cy="120" r="120" fill="#141518"/><circle cx="120" cy="120" r="104" fill="var(--g)"/><circle cx="120" cy="120" r="84" fill="none" stroke="var(--s2)" stroke-width="12"/>
<path d="M120 36A84 84 0 1 1 47 162" fill="none" stroke="url(#g)" stroke-width="12" stroke-linecap="round"/><circle cx="120" cy="120" r="30" fill="url(#g)"/>
<rect x="107" y="105" width="9" height="30" rx="3" fill="var(--on)"/><rect x="124" y="105" width="9" height="30" rx="3" fill="var(--on)"/></svg>
<div><p class="cap">Web UI</p><h1>M5Dial</h1><p id="fw"></p></div></header>
<p id="msg" role="status" aria-live="polite"></p>
<section><h2>Firmware update</h2><p class="muted" id="otaInfo">Downloads the latest firmware through this hotspot (mobile data on).</p>
<progress id="otaProg" max="1" value="0" hidden></progress>
<div class="row"><button class="ghost" id="otaCheck">Check for update</button><button id="otaGo" hidden>Install</button></div></section>
<section><h2>Settings</h2><div id="set"></div><div class="row"><button id="save">Save</button></div></section>
<section><h2>Page order</h2><p class="muted">Swipe up = next page. The first one opens after the boot screen.</p><div id="pages"></div><div class="row"><button id="save4">Save</button></div></section>
<section><h2>LEDs</h2><div id="led"></div><div class="row"><button id="save2">Save</button></div></section>
<section><h2>Scenes</h2><p class="muted">Scenes page: one press sets the LEDs, then the headlights. A scene with no name is hidden. Headlight modes: names from the last connection to the relay.</p><div id="scenes"></div><div class="row"><button id="save5">Save</button></div></section>
<section><h2>Wi-Fi (hotspot for updates)</h2>
<label>Name<input id="ssid" maxlength="32" autocomplete="off"></label>
<label>Password<input id="pass" type="password" maxlength="63" placeholder="unchanged" autocomplete="off"></label>
<div class="row"><button id="save3">Save</button></div></section>
<section><h2>Paired devices</h2><div id="devs"></div><p class="muted">Forgotten when the M5Dial restarts (after "Done").</p></section>
<section><h2>Config file</h2><div class="row"><button class="ghost" id="exp">Export</button>
<label style="border:0;padding:0"><input type="file" id="imp" accept=".json,application/json" hidden><button class="ghost" id="impb">Import</button></label></div></section>
<div class="row"><button id="done">Done: restart the M5Dial</button></div>
</main><script>
const $=id=>document.getElementById(id);let cfg={},order=[];
const msg=t=>$("msg").textContent=t;
const ACC=[["#ff7a45","#ff2e7e"],["#3ee0ff","#4a6dff"],["#d4ff4a","#2fe39a"],["#ffd84a","#ff8f3d"],["#ffb3c2","#ff4d6d"],["#ffffff","#9d9dab"]];
const accent=i=>{const c=ACC[i]||ACC[0];document.documentElement.style.setProperty("--a",c[0]);document.documentElement.style.setProperty("--b",c[1])};
const opts={encSteps:[[1,"1 pulse"],[2,"2 pulses"],[3,"3 pulses"],[4,"4 pulses"]],
briMode:[[0,"Day"],[1,"Night"],[2,"Auto"]],nightFrom:[...Array(24).keys()].map(h=>[h,h+":00"]),nightTo:[...Array(24).keys()].map(h=>[h,h+":00"]),
notifMode:[[0,"Off"],[1,"Sender"],[2,"Full"]],haptic:[[1,"On"],[0,"Off"]]};
const names={encSteps:"Wheel",dimAfterS:"Dim after",sleepAfterMin:"Power off",briDay:"Day level",briNight:"Night level",
briMode:"Brightness",nightFrom:"Night from",nightTo:"Night until",notifMode:"Notifications",accent:"Accent",haptic:"Click"};
function sel(key,list){const s=document.createElement("select");s.id="f_"+key;
 if(!list.some(o=>o[0]==cfg[key]))list=[[cfg[key],String(cfg[key])],...list];
 for(const [v,t] of list){const o=new Option(t,v);o.selected=v==cfg[key];s.add(o)}return s}
function row(parent,text,el){const l=document.createElement("label");l.append(text,el);parent.append(l)}
function render(){
 $("fw").textContent="Firmware v"+cfg.firmware;const set=$("set");set.textContent="";
 opts.accent=cfg.accents.map((n,i)=>[i,n]);
 const unit={dimAfterS:" s",sleepAfterMin:" min",briDay:" %",briNight:" %"};  // listes du M5Dial (src/settings.h)
 for(const k in unit)opts[k]=cfg.opts[k].map(v=>[v,v?v+unit[k]:"Never"]);
 for(const k in names)row(set,names[k],sel(k,opts[k]));accent(cfg.accent);$("f_accent").onchange=e=>accent(+e.target.value);
 const led=$("led");led.textContent="";
 row(led,"Colour",sel("ledColor",cfg.ledColors.map((n,i)=>[i,n])));
 const c=document.createElement("input");c.type="checkbox";c.id="f_ledCustom";c.checked=!!cfg.ledCustom;c.style.minHeight="auto";row(led,"Use hue instead",c);
 for(const [k,t,lo,hi] of [["ledHue","Hue",0,359],["ledBri","Brightness",5,100]]){const r=document.createElement("input");r.type="range";r.min=lo;r.max=hi;r.value=cfg[k];r.id="f_"+k;r.setAttribute("aria-label",t);row(led,t,r)}
 scenes();order=[...cfg.pageOrder].map(Number);pages();
 $("ssid").value=cfg.wifiSsid;const d=$("devs");d.textContent="";
 if(!cfg.devices.length)d.innerHTML='<p class="muted">None.</p>';
 for(const dev of cfg.devices){const r=document.createElement("div");r.className="dev";const b=document.createElement("button");b.className="ghost";b.textContent="Forget";
  b.onclick=()=>post("/forget?id="+encodeURIComponent(dev.id)).then(()=>msg("Will be forgotten at restart: "+(dev.name||dev.id)));
  r.append(dev.name||dev.id.split("/")[0],b);d.append(r)}
}
// Scènes : "nom|led|couleur|teinte|teinte?|luminosité|phares" (src/settings.h)
function scenes(){const box=$("scenes");box.textContent="";
 const modes=[[-1,"Unchanged"],...cfg.relayModes.map((n,i)=>[i,(i+1)+". "+(n||"(empty)")]).filter((m,i)=>cfg.relayModes[i]||!cfg.relayModes.some(Boolean)&&i<4)];
 for(let i=0;i<4;i++){const v=String(cfg["sc"+i]).split("|"),[name,led,col,hue,cus,bri,mode]=[v[0],...v.slice(1).map(Number)];
  const s=document.createElement("div");s.style.marginBottom="10px";const h=document.createElement("p");h.className="cap";h.textContent="Scene "+(i+1);s.append(h);
  const n=document.createElement("input");n.id="s"+i+"n";n.maxLength=16;n.value=name;n.placeholder="Name (empty = hidden)";row(s,"Name",n);
  const mk=(id,list,val)=>{const e=document.createElement("select");e.id=id;for(const [x,t] of list){const o=new Option(t,x);o.selected=x==val;e.add(o)}return e};
  row(s,"LEDs",mk("s"+i+"l",[[0,"Unchanged"],[1,"Off"],[2,"On"]],led));
  row(s,"Colour",mk("s"+i+"c",[...cfg.ledColors.map((t,k)=>[k,t]),[-1,"Hue"]],cus?-1:col));
  for(const [k,t,lo,hi,val] of [["h","Hue",0,359,hue],["b","Brightness",5,100,bri]]){const r=document.createElement("input");r.type="range";r.min=lo;r.max=hi;r.value=val;r.id="s"+i+k;r.setAttribute("aria-label","Scene "+(i+1)+" "+t);row(s,t,r)}
  const ml=modes.some(m=>m[0]==mode)?modes:[...modes,[mode,(mode+1)+". (unknown)"]];row(s,"Headlights",mk("s"+i+"m",ml,mode));box.append(s)}}
function cut16(s){const e=new TextEncoder();while(e.encode(s).length>16)s=[...s].slice(0,-1).join("");return s}  // 16 octets (é = 2)
function sceneText(i){const g=k=>$("s"+i+k).value,c=+g("c");
 return cut16(g("n").replace(/\|/g,"").trim()).trim()+"|"+g("l")+"|"+(c<0?0:c)+"|"+g("h")+"|"+(c<0?1:0)+"|"+g("b")+"|"+g("m")}
function pages(){const p=$("pages");p.textContent="";order.forEach((n,i)=>{const r=document.createElement("div");r.className="dev";
 const b=document.createElement("span");b.className="row";b.style.margin="0";
 for(const [t,d,l] of [["↑",-1,"up"],["↓",1,"down"]]){const k=document.createElement("button");k.className="ghost";k.textContent=t;k.setAttribute("aria-label",cfg.pages[n]+" "+l);
  k.disabled=order[i+d]===undefined;k.onclick=()=>{[order[i],order[i+d]]=[order[i+d],order[i]];pages()};b.append(k)}
 r.append((i+1)+". "+cfg.pages[n],b);p.append(r)})}
async function post(url,body,type){const r=await fetch(url,{method:"POST",body,headers:type?{"Content-Type":type}:{}});const j=await r.json();
 if(!r.ok)throw new Error(j.error||r.status);if(j.firmware){cfg=j;render()}return j}
function gather(){const o={};for(const k in names)o[k]=+$("f_"+k).value;o.ledColor=+$("f_ledColor").value;o.ledCustom=$("f_ledCustom").checked?1:0;
 o.ledHue=+$("f_ledHue").value;o.ledBri=+$("f_ledBri").value;o.pageOrder=order.join("");for(let i=0;i<4;i++)o["sc"+i]=sceneText(i);return o}
async function save(extra){try{await post("/config",JSON.stringify({...gather(),...extra}),"application/json");msg("Saved.")}catch(e){msg("Refused: "+e.message)}}
$("save").onclick=$("save2").onclick=$("save4").onclick=$("save5").onclick=()=>save({});
$("save3").onclick=()=>{const w={wifiSsid:$("ssid").value};if($("pass").value)w.wifiPass=$("pass").value;save(w).then(()=>$("pass").value="")};
$("exp").onclick=()=>{const c={...cfg};for(const k of["accents","ledColors","opts","devices","pages","relayModes"])delete c[k];
 delete c.wifiSsid;  // sans son mot de passe (jamais envoyé à la page), il ne servirait à rien dans le fichier
 const a=document.createElement("a");a.href=URL.createObjectURL(new Blob([JSON.stringify(c,null,1)],{type:"application/json"}));a.download="m5dial-config.json";a.click()};
$("impb").onclick=()=>$("imp").click();
$("imp").onchange=async e=>{const f=e.target.files[0];if(!f)return;try{const c=JSON.parse(await f.text());delete c.firmware;if(!c.wifiPass)delete c.wifiSsid;
 await post("/config",JSON.stringify(c),"application/json");msg("Imported.")}catch(err){msg("Import refused: "+err.message)}};
// Mise à jour : /ota/check lit la version publiée, /ota/install la lance, /ota/status relaie l'écran du M5Dial
$("otaCheck").onclick=async()=>{$("otaCheck").disabled=true;$("otaGo").hidden=true;$("otaInfo").textContent="Checking...";
 try{const j=await post("/ota/check"),same=j.latest==j.current;$("otaGo").hidden=same&&!j.relay;
  $("otaInfo").textContent=same?(j.relay?"New firmware for the headlights relay (M5Dial up to date: v"+j.current+").":"Up to date: v"+j.current):"v"+j.latest+" available (installed: v"+j.current+")."}
 catch(e){$("otaInfo").textContent="Check failed: "+e.message}finally{$("otaCheck").disabled=false}};
$("otaGo").onclick=async()=>{if(!confirm("Install the update? The M5Dial restarts at the end, settings are kept."))return;
 $("otaGo").hidden=true;$("otaCheck").disabled=$("done").disabled=true;
 try{await post("/ota/install")}catch(e){$("otaInfo").textContent="Refused: "+e.message;$("otaCheck").disabled=$("done").disabled=false;return}
 let last="";const poll=async()=>{try{const s=await(await fetch("/ota/status")).json();last=s.title;
   $("otaInfo").textContent=s.title+": "+s.line+(s.line2?" ("+s.line2+")":"");$("otaProg").hidden=!(s.progress>=0);if(s.progress>=0)$("otaProg").value=s.progress;setTimeout(poll,1000)}
  catch(e){$("otaProg").hidden=true;$("otaInfo").textContent=last=="Updated"?"Updated: the M5Dial restarts, Bluetooth comes back in a few seconds.":"The M5Dial restarted"+(last=="Error"?" after an error (see above).":".")}};poll()};
$("done").onclick=()=>post("/exit").finally(()=>msg("The M5Dial restarts: Bluetooth comes back in a few seconds."));
fetch("/config").then(r=>r.json()).then(j=>{cfg=j;render()}).catch(()=>msg("Could not read the settings."));
</script></body></html>)HTML";
