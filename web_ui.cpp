#include "web_ui.h"
#include <WiFi.h>

String getWebPage() {
  String h = R"rawliteral(<!DOCTYPE html><html lang="en"><head>
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<meta charset="utf-8"><title>Robot — Alive</title><style>
*{box-sizing:border-box;margin:0;padding:0}
body{background:#0a0a0f;color:#eee;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;-webkit-tap-highlight-color:transparent;overflow-x:hidden;min-height:100vh}
.c{max-width:500px;margin:0 auto;padding:10px;padding-bottom:30px}
.hd{text-align:center;padding:12px 0;border-bottom:1px solid #222;margin-bottom:12px}
.hd h1{font-size:20px;font-weight:700;color:#fff}
.hd .i{font-size:11px;color:#666;margin-top:4px}
.cd{background:#14141c;border:1px solid #222;border-radius:16px;padding:14px;margin-bottom:10px}
.ct{font-size:12px;color:#888;text-transform:uppercase;letter-spacing:1px;margin-bottom:10px}
.sd{text-align:center;padding:8px 0}
.me{font-size:42px;display:block;margin-bottom:6px;line-height:1;animation:bp 2s ease-in-out infinite}
@keyframes bp{0%,100%{transform:scale(1)}50%{transform:scale(1.08)}}
.ml{font-size:32px;font-weight:800;margin:6px 0 14px;letter-spacing:2px;text-shadow:0 0 18px currentColor;transition:color .4s}
.m-sub{font-size:11px;color:#555;margin-bottom:10px;text-transform:uppercase;letter-spacing:1px}
.m-euphoric{color:#facc15}.m-happy{color:#4ade80}.m-playful{color:#fb923c}
.m-curious{color:#a78bfa}.m-calm{color:#34d399}.m-bored{color:#6b7280}
.m-lonely{color:#818cf8}.m-anxious{color:#fcd34d}.m-angry{color:#f87171}
.m-scared{color:#fbbf24}.m-sad{color:#60a5fa}.m-sleepy{color:#9ca3af}
.m-dreaming{color:#c084fc}.m-surprised{color:#22d3ee}
.m-content{color:#86efac}.m-jealous{color:#f472b6}
.tb{background:#1e1e2e;border:1px solid #333;border-radius:12px;padding:10px 12px;font-size:13px;font-style:italic;color:#aaa;margin-top:8px;min-height:36px;text-align:center;transition:opacity .3s}
.ja{display:flex;justify-content:center;padding:10px 0}
.jb{width:min(70vw,280px);height:min(70vw,280px);border-radius:50%;background:radial-gradient(circle,#1a1a2e 0%,#0f0f1a 70%);border:2px solid #333;position:relative;touch-action:none;user-select:none}
.jc{position:absolute;top:50%;left:50%;transform:translate(-50%,-50%);width:80%;height:80%}
.jc::before,.jc::after{content:'';position:absolute;background:#222}
.jc::before{width:1px;height:100%;left:50%}.jc::after{height:1px;width:100%;top:50%}
.jk{width:80px;height:80px;border-radius:50%;background:linear-gradient(135deg,#667,#334);border:2px solid #99a;position:absolute;left:50%;top:50%;transform:translate(-50%,-50%);box-shadow:0 4px 15px rgba(0,0,0,.5);pointer-events:none}
.jl{text-align:center;font-size:11px;color:#555;margin-top:8px}
.bg{display:grid;gap:8px}.b2{grid-template-columns:1fr 1fr}.b3{grid-template-columns:1fr 1fr 1fr}
@media(max-width:350px){.b3{grid-template-columns:1fr 1fr}}
.btn{padding:14px 8px;border:none;border-radius:12px;font-size:14px;font-weight:600;color:#fff;cursor:pointer;touch-action:manipulation;transition:opacity .1s;min-height:48px}
.btn:active{opacity:.7}
.bl1{background:#2563eb}.blr{background:#dc2626}.blg{background:#16a34a}.blo{background:#ea580c}
.blp{background:#9333ea}.blgy{background:#374151}.blpk{background:#ec4899}.blcy{background:#0891b2}.bly{background:#ca8a04}
.sb{background:#111;border:1px solid #222;border-radius:12px;padding:10px 12px;font-size:11px;color:#666;display:flex;flex-wrap:wrap;gap:6px}
.sp{background:#1a1a24;padding:4px 8px;border-radius:8px;font-size:11px}.sp .vl{color:#aaa}
.stb{width:100%;padding:18px;font-size:18px;font-weight:800;letter-spacing:2px}
.hb{display:inline-block;animation:pu 1.2s ease-in-out infinite}
.lrn-grid{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:10px}
.lrn-stat{background:#1a1a24;border-radius:10px;padding:10px;text-align:center}
.lrn-stat .n{font-size:22px;font-weight:700;color:#a78bfa}
.lrn-stat .l{font-size:10px;color:#666;text-transform:uppercase;letter-spacing:1px;margin-top:2px}
.lrn-note{font-size:11px;color:#555;text-align:center;margin-top:8px;line-height:1.4}
#exportStatus{font-size:12px;color:#4ade80;text-align:center;min-height:18px;margin-top:6px}
@keyframes pu{0%,100%{transform:scale(1)}50%{transform:scale(1.15)}}
</style></head><body><div class="c">
<div class="hd"><h1><span class="hb">🤖</span> Noby <span class="hb">❤️</span></h1><div class="i">AP: Noby | <span id="ip">{{IP}}</span></div></div>
<div class="cd"><div class="ct">🧠 Soul</div><div class="sd">
<span class="me" id="moodE">🤔</span>
<div class="ml" id="moodL">CURIOUS</div>
<div class="m-sub" id="moodSub">Current Emotion</div>
<div class="tb" id="thought">"Hello! I just woke up…"</div>
</div></div>
<div class="cd"><div class="ct">🎮 Drive</div><div class="ja"><div id="joy" class="jb"><div class="jc"></div><div id="knob" class="jk"></div></div></div><div class="jl">Drag to drive · Release to stop</div></div>
<div class="cd"><div class="ct">🎭 Expressions</div><div class="bg b3">
<button class="btn blg" onclick="fc('happy')">😊</button>
<button class="btn blo" onclick="fc('angry')">😠</button>
<button class="btn bl1" onclick="fc('surprised')">😲</button>
<button class="btn blgy" onclick="fc('sad')">😢</button>
<button class="btn blpk" onclick="fc('love')">😍</button>
<button class="btn blcy" onclick="fc('wink')">😉</button>
<button class="btn blp" onclick="fc('sleepy')">😴</button>
<button class="btn bly" onclick="fc('cool')">😎</button>
<button class="btn blpk" onclick="fc('cute')">🥰</button>
<button class="btn blr" onclick="fc('scared')">😨</button>
<button class="btn blgy" onclick="fc('suspicious')">🤨</button>
<button class="btn blo" onclick="fc('excited')">🤩</button>
</div></div>
<div class="cd"><div class="ct">⚡ Controls</div><div class="bg b2">
<button class="btn blgy" onclick="cm('/api/led/d2/toggle')">💡 Flash</button>
<button class="btn blpk" onclick="cm('/api/led/d12/toggle')">🩷 PINK</button>
<button class="btn bl1" onclick="cm('/api/beep')">🔊 BEEP</button>
<button class="btn blgy" onclick="cm('/api/blink')">👁 BLINK</button>
<button class="btn blg" onclick="cm('/api/pet')">🤗 PET</button>
<button class="btn blp" onclick="cm('/api/tickle')">🤣 TICKLE</button>
<button class="btn blg" id="buzzerBtn" onclick="cm('/api/buzzer/toggle')">🔊 BUZZER: ON</button>
<button class="btn blr" onclick="resetMemory()">🗑 RESET MEMORY</button>
</div></div>
<div class="cd"><div class="ct">🧠 Learning Log</div>
<div class="lrn-grid">
  <div class="lrn-stat"><div class="n" id="lrnSteps">0</div><div class="l">Train Steps</div></div>
  <div class="lrn-stat"><div class="n" id="lrnBias">—</div><div class="l">Preferred Action</div></div>
  <div class="lrn-stat"><div class="n" id="lrnInter">0</div><div class="l">Lifetime Interactions</div></div>
  <div class="lrn-stat"><div class="n" id="lrnEvents">0</div><div class="l">Events in Buffer</div></div>
</div>
<div class="bg b2">
<button class="btn blp" onclick="exportLearning()">📥 EXPORT LOG</button>
<button class="btn bl1" onclick="copyLearning()">📋 COPY JSON</button>
</div>
<div id="exportStatus"></div>
<div class="lrn-note">Saves weights + recent events.<br>Use after demos — more people = more training data.</div>
</div>
<div class="sb" id="st">Loading…</div>
</div>
<script>
const J=document.getElementById('joy'),K=document.getElementById('knob');
let ac=false,ct={x:0,y:0},rd=1,ls=0,tm=null;
function cl(v,a,b){return Math.max(a,Math.min(b,v))}
function ly(){const r=J.getBoundingClientRect();ct={x:r.left+r.width/2,y:r.top+r.height/2};rd=r.width/2-40}
function sk(dx,dy){const m=rd,nx=cl(dx,-m,m),ny=cl(dy,-m,m);K.style.left=(50+(nx/(m*2))*100)+'%';K.style.top=(50+(ny/(m*2))*100)+'%';return{nx,ny}}
function rk(){K.style.left='50%';K.style.top='50%'}
async function cm(p){try{await fetch(p,{cache:'no-store'})}catch(e){}rf()}
async function fc(n){await cm('/api/face/'+n)}
function sm(){rk();cm('/api/stop')}
function sd(dx,dy){if(!ac)return;const n=Date.now();if(n-ls<40){clearTimeout(tm);tm=setTimeout(()=>sd(dx,dy),40);return}ls=n;const m=rd,x=Math.round(cl(dx/m,-1,1)*100),y=Math.round(cl(-dy/m,-1,1)*100);fetch('/api/drive?x='+x+'&y='+y,{cache:'no-store'}).catch(()=>{})}
function pm(e){if(!ac)return;const s=sk(e.clientX-ct.x,e.clientY-ct.y);sd(s.nx,s.ny);e.preventDefault()}
function ps(e){ac=true;J.setPointerCapture(e.pointerId);ly();const s=sk(e.clientX-ct.x,e.clientY-ct.y);sd(s.nx,s.ny);e.preventDefault()}
function pe(){if(!ac)return;ac=false;clearTimeout(tm);tm=null;rk();cm('/api/stop')}
J.addEventListener('pointerdown',ps);
J.addEventListener('pointermove',pm);
J.addEventListener('pointerup',pe);
J.addEventListener('pointercancel',pe);
J.addEventListener('touchstart',function(e){e.preventDefault()},{passive:false});
J.addEventListener('contextmenu',function(e){e.preventDefault()});
window.addEventListener('resize',ly);
function resetMemory(){
  if(!confirm('This will erase all learned behaviour and long-term traits. Continue?')) return;
  cm('/api/memory/reset');
}
const mc={'EUPHORIC':'m-euphoric','HAPPY':'m-happy','PLAYFUL':'m-playful','CURIOUS':'m-curious','CALM':'m-calm','BORED':'m-bored','LONELY':'m-lonely','ANXIOUS':'m-anxious','ANGRY':'m-angry','SCARED':'m-scared','SAD':'m-sad','SLEEPY':'m-sleepy','DREAMING':'m-dreaming','SURPRISED':'m-surprised','CONTENT':'m-content','JEALOUS':'m-jealous'};
const me={'EUPHORIC':'🤩','HAPPY':'😊','PLAYFUL':'🤪','CURIOUS':'🤔','CALM':'😌','BORED':'😐','LONELY':'😔','ANXIOUS':'😟','ANGRY':'😠','SCARED':'😨','SAD':'😢','SLEEPY':'😴','DREAMING':'💤','SURPRISED':'😲','CONTENT':'☺️','JEALOUS':'😒'};
const th={'EUPHORIC':["I'M SO HAPPY!!","Everything is AMAZING!","Life is beautiful!","YAAAAY!"],'HAPPY':["Things are pretty good!","I feel warm inside :)","What a nice day!"],'PLAYFUL':["Wanna play?","Catch me if you can!","Hehe!","Let's do something fun!"],'CURIOUS':["What's over there?","Hmm, interesting…","Tell me more!","*looks around*"],'CALM':["All is peaceful…","Just vibing","Nice and quiet"],'BORED':["Is that all?","…so boring","Entertain me?","*sigh* nothing to do"],'LONELY':["Is anyone there?","I miss you…","Please come back","…hello?"],'ANXIOUS':["Something feels off…","I don't like this…","*nervous*"],'ANGRY':["HMPH!","Don't touch me!","I'm NOT happy!","Leave me alone!"],'SCARED':["W-what was that?!","I'm scared!","*hides*","Stay away!"],'SAD':["*sigh*","…I don't feel good","I need a hug","…"],'SLEEPY':["*yaaawn*","So sleepy…","zzz…","Need rest…"],'DREAMING':["zzz… friends…","zzz… running…","zzz… happy…"],'SURPRISED':["Whoa!!","I didn't expect that!","Ah!","!!"],'CONTENT':["This is nice…","I feel settled","Happy to see you"],'JEALOUS':["Hey, pay attention to ME","Don't ignore me","Hmph."]};
let lt='',tt=0,lastMood='';
function gt(m){const l=th[m]||th['CALM'];let t;do{t=l[Math.floor(Math.random()*l.length)]}while(t===lt&&l.length>1);lt=t;return t}
async function rf(){try{
const r=await fetch('/status',{cache:'no-store'}),s=await r.json();
if(s.soul){
  const m=s.soul.mood;
  const ml=document.getElementById('moodL');
  const meEl=document.getElementById('moodE');
  ml.textContent=m;
  ml.className='ml '+(mc[m]||'m-calm');
  meEl.textContent=me[m]||'🤖';
  if(m!==lastMood){lastMood=m;tt=0;}
  const n=Date.now();
  if(n-tt>4000){tt=n;const tb=document.getElementById('thought');tb.style.opacity='0';setTimeout(()=>{tb.textContent='"'+gt(m)+'"';tb.style.opacity='1';},200);}
}
const bb=document.getElementById('buzzerBtn');
if(s.buzzerEnabled){bb.textContent='🔊 BUZZER: ON';bb.className='btn blg';}
else{bb.textContent='🔇 BUZZER: OFF';bb.className='btn blgy';}
let learnInfo='';
if(s.learner){
  learnInfo='<span class="sp">Learn: <span class="vl">'+s.learner.trainSteps+' steps</span></span><span class="sp">Bias: <span class="vl">'+s.learner.preferred+'</span></span>';
  const stepsEl=document.getElementById('lrnSteps');
  const biasEl=document.getElementById('lrnBias');
  const interEl=document.getElementById('lrnInter');
  if(stepsEl) stepsEl.textContent=s.learner.trainSteps;
  if(biasEl) biasEl.textContent=(actionNames[s.learner.preferred]||s.learner.preferred);
  if(interEl&&s.soul) interEl.textContent=s.soul.totalInteractions||0;
  const evEl=document.getElementById('lrnEvents');
  if(evEl&&s.learner.eventCount!==undefined) evEl.textContent=s.learner.eventCount;
}
document.getElementById('st').innerHTML='<span class="sp">Face: <span class="vl">'+s.emotion+'</span></span><span class="sp">MA: <span class="vl">'+s.motorA+' '+s.motorASpeed+'</span></span><span class="sp">MB: <span class="vl">'+s.motorB+' '+s.motorBSpeed+'</span></span><span class="sp">♥ <span class="vl">'+(s.soul?s.soul.totalInteractions:0)+'</span></span>'+learnInfo+'<span class="sp">'+Math.floor(s.uptime/1000)+'s</span>';
}catch(e){document.getElementById('st').innerText='Offline'}}
const actionNames=['wander','spin','nudge','dance','explore','retreat'];
async function exportLearning(){
  const el=document.getElementById('exportStatus');
  el.textContent='Exporting…';
  try{
    const r=await fetch('/api/export/learning',{cache:'no-store'});
    const data=await r.json();
    const blob=new Blob([JSON.stringify(data,null,2)],{type:'application/json'});
    const a=document.createElement('a');
    a.href=URL.createObjectURL(blob);
    a.download='noby-learning-'+Date.now()+'.json';
    a.click();
    URL.revokeObjectURL(a.href);
    el.textContent='Saved! Steps: '+(data.trainSteps||0)+' · Events: '+(data.events?data.events.length:0);
  }catch(e){el.textContent='Export failed — stay on Noby Wi-Fi';}
}
async function copyLearning(){
  const el=document.getElementById('exportStatus');
  el.textContent='Copying…';
  try{
    const r=await fetch('/api/export/learning',{cache:'no-store'});
    const text=await r.text();
    await navigator.clipboard.writeText(text);
    el.textContent='Copied to clipboard! Paste it anywhere.';
  }catch(e){el.textContent='Copy failed — try Export instead';}
}
ly();rf();setInterval(rf,500);
</script></body></html>)rawliteral";
  h.replace("{{IP}}", WiFi.softAPIP().toString());
  return h;
}
