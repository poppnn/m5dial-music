// Web UI du relais phares (servie par main.cpp), même style que celle du M5Dial. Pas de police externe : le
// téléphone est sur le Wi-Fi du C3, sans Internet.
#pragma once
#include <pgmspace.h>

static const char PAGE_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>M5Dial Headlights</title>
<style>
:root{color-scheme:dark;--g:#0b0b0f;--s1:#17171d;--s2:#23232b;--ln:#2e2e38;--ink:#f5f5f7;--i2:#b3b3be;--i3:#8a8a97;--on:#0b0b0f;--a:#ff7a45;--b:#ff2e7e;--ok:#2fe39a;--bad:#ff5a6a}
*{box-sizing:border-box}body{margin:0;color:var(--ink);font:500 16px/1.45 system-ui,-apple-system,sans-serif;background:var(--g)}
main{max-width:560px;margin:0 auto;padding:20px 16px 32px}h1{font-size:28px;font-weight:800;letter-spacing:-.03em;margin:8px 0 4px}
h2{font-size:12px;font-weight:700;letter-spacing:.14em;text-transform:uppercase;color:var(--i3);margin:0 0 8px}
#msg{min-height:22px;margin:0 0 4px;color:var(--a);font-weight:600}.muted{color:var(--i3);font-size:14px;margin:0 0 6px}
section{background:var(--s1);border:1px solid var(--ln);border-radius:24px;padding:16px 18px;margin:12px 0}
input{font:inherit;font-weight:600;color:var(--ink);background:var(--s2);border:1px solid var(--ln);border-radius:99px;padding:7px 14px;min-height:40px;width:100%}
input[type=file]{border:0;background:none;padding:0;color:var(--i2);font-size:14px}
input[type=file]::file-selector-button{font:inherit;font-weight:700;color:var(--ink);background:var(--s2);border:1px solid var(--ln);border-radius:99px;padding:7px 14px;margin-right:10px}
button{font:inherit;font-weight:700;border:0;border-radius:99px;padding:10px 20px;min-height:44px;background:linear-gradient(135deg,var(--a),var(--b));color:var(--on);cursor:pointer}
button.ghost{background:var(--s2);color:var(--ink);border:1px solid var(--ln);padding:8px 16px}
button:focus-visible,input:focus-visible{outline:2px solid var(--a);outline-offset:2px}
.row{display:flex;flex-wrap:wrap;gap:10px;margin-top:10px;align-items:center}.info{font-size:14px;margin:6px 0 0}.ok{color:var(--ok)}.bad{color:var(--bad)}
</style></head><body><main>
<h1>Headlights</h1><p class="muted">One Flipper Zero .sub file per mode (Read RAW of about 2 seconds, or a decoded Princeton key), up to 8 modes. The M5Dial shows only the modes that have a file, with their names.</p>
<p id="msg" role="status" aria-live="polite"></p>
<div id="slots"></div>
<section><h2>M5Dial</h2><p class="muted" id="peer"></p><div class="row"><button class="ghost" id="forget">Forget the M5Dial</button></div></section>
<section><h2>Firmware</h2><p class="muted" id="ver"></p><label class="muted" for="fw">Update: relay-firmware.bin, from the web flasher page</label>
<div class="row"><input type="file" id="fw" accept=".bin"></div></section>
<p class="muted">Press BOOT again to turn this Wi-Fi off (or it turns off 10 min after your phone leaves).</p>
</main><script>
const $=id=>document.getElementById(id),msg=t=>$("msg").textContent=t;
const post=(u,body)=>fetch(u,{method:"POST",body}).then(r=>r.json().then(j=>{if(!r.ok)throw new Error(j.error||r.status);return j}));
function load(){fetch("/state").then(r=>r.json()).then(s=>{
 if(!s.radio)msg("CC1101 not found: check the wiring, then restart the board.");
 $("ver").textContent="Version "+s.ver;
 $("peer").textContent=s.peer?"Paired with "+s.peer+". Only this M5Dial can send modes.":"Not paired yet: the first M5Dial that connects is kept.";
 $("slots").innerHTML="";
 s.slots.forEach((x,i)=>{const e=document.createElement("section");
  e.innerHTML=`<h2>Mode ${i+1}</h2><label class="muted" for="n${i}">Name on the M5Dial</label>
  <div class="row"><input id="n${i}" maxlength="20"><button class="ghost" data-a="name">Save name</button></div>
  <p class="info ${x.ok?"ok":"bad"}"></p>
  <div class="row"><input type="file" accept=".sub" aria-label="Mode ${i+1} .sub file"></div>
  <div class="row"><button data-a="test">Test</button><button class="ghost" data-a="clear">Remove</button></div>`;
  e.querySelector("input").value=x.name;e.querySelector(".info").textContent=x.ok?x.info:"No file ("+x.info+")";
  e.querySelector("input[type=file]").onchange=ev=>{const f=ev.target.files[0];if(!f)return;const d=new FormData();d.append("f",f);
   msg("Sending...");post("/upload?i="+i,d).then(()=>{msg("Mode "+(i+1)+" saved.");load()}).catch(err=>msg("Refused: "+err.message))};
  e.querySelectorAll("button").forEach(b=>b.onclick=()=>{const a=b.dataset.a;
   const q=a=="name"?"/name?i="+i+"&n="+encodeURIComponent($("n"+i).value):"/"+a+"?i="+i;
   post(q).then(()=>{msg(a=="test"?"Mode "+(i+1)+" sent.":"Done.");if(a!="test")load()}).catch(err=>msg(err.message))});
  $("slots").append(e)});
}).catch(()=>msg("Board not reachable."))}
$("fw").onchange=ev=>{const f=ev.target.files[0];if(!f)return;const d=new FormData();d.append("f",f);
 msg("Installing, keep this page open...");post("/update",d).then(()=>msg("Installed: the relay restarts. Press BOOT to open this page again.")).catch(err=>msg("Refused: "+err.message))};
$("forget").onclick=()=>post("/forget").then(()=>{msg("Forgotten: the next M5Dial that connects is kept.");load()});
load();
</script></main></body></html>)HTML";
