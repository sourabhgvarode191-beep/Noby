#pragma once
#include <pgmspace.h>

static const char WEB_COCKPIT_HTML[] PROGMEM = R"NOBYHTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>NobyOS 2.0 Cockpit</title>
<style>
:root{--bg:#090b12;--card:#131724;--line:#232a3d;--txt:#eef2ff;--mut:#7c88a8;--acc:#38bdf8;--pink:#f472b6;--ok:#4ade80;--warn:#fbbf24;--bad:#f87171;--pur:#a78bfa}
*{box-sizing:border-box;margin:0;padding:0}
body{background:var(--bg);color:var(--txt);font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;min-height:100vh;-webkit-tap-highlight-color:transparent;padding-bottom:28px}
.wrap{max-width:560px;margin:0 auto;padding:10px}
.top{display:flex;justify-content:space-between;align-items:center;padding:10px 12px;background:var(--card);border:1px solid var(--line);border-radius:16px;margin-bottom:10px}
.brand{display:flex;align-items:center;gap:8px}
.brand h1{font-size:17px;font-weight:800;letter-spacing:.3px}
.badge{font-size:10px;font-weight:700;padding:3px 8px;border-radius:999px;background:#1d2538;color:var(--acc);text-transform:uppercase;letter-spacing:.7px}
.badge.ok{background:#122d20;color:var(--ok)}.badge.bad{background:#32161a;color:var(--bad)}
.tabs{display:grid;grid-template-columns:repeat(5,1fr);gap:5px;margin-bottom:10px}
.tab{background:var(--card);border:1px solid var(--line);color:var(--mut);padding:9px 4px;border-radius:11px;font-size:11px;font-weight:700;cursor:pointer;text-align:center}
.tab.act{background:#1c2540;border-color:var(--acc);color:#fff}
.pane{display:none}.pane.act{display:block}
.card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:12px;margin-bottom:10px}
.ct{font-size:11px;color:var(--mut);text-transform:uppercase;letter-spacing:1px;margin-bottom:8px;display:flex;justify-content:space-between;align-items:center}
.oled-box{background:#020307;border:2px solid #2b3550;border-radius:12px;padding:6px;display:flex;flex-direction:column;align-items:center}
canvas#oled{width:100%;max-width:320px;aspect-ratio:2/1;image-rendering:pixelated;border-radius:6px;background:#000}
.oled-bar{display:flex;gap:5px;flex-wrap:wrap;margin-top:8px;justify-content:center}
.pill{background:#1b2134;border:1px solid var(--line);color:var(--txt);padding:5px 9px;border-radius:8px;font-size:11px;font-weight:600;cursor:pointer}
.pill.act{background:var(--acc);color:#04101a;border-color:var(--acc)}
.row{display:flex;gap:8px;align-items:center}.row>*{flex:1}
input,select,textarea{width:100%;background:#0c101b;border:1px solid var(--line);color:var(--txt);border-radius:10px;padding:9px 10px;font-size:13px;outline:none}
input:focus,select:focus,textarea:focus{border-color:var(--acc)}
.btn{padding:10px 12px;border:none;border-radius:11px;font-size:13px;font-weight:700;color:#fff;cursor:pointer;touch-action:manipulation}
.btn:active{opacity:.75}
.b-acc{background:#0284c7}.b-ok{background:#16a34a}.b-bad{background:#dc2626}.b-pur{background:#7c3aed}.b-pnk{background:#db2777}.b-gry{background:#2d364d}.b-amb{background:#d97706}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:7px}
.grid3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:7px}
.grid4{display:grid;grid-template-columns:repeat(4,1fr);gap:6px}
.joy-wrap{display:flex;flex-direction:column;align-items:center;padding:6px 0}
.joy{width:min(62vw,230px);height:min(62vw,230px);border-radius:50%;background:radial-gradient(circle,#1b243b 0%,#0b0f1c 75%);border:2px solid #2f3b5b;position:relative;touch-action:none;user-select:none}
.joy::before,.joy::after{content:'';position:absolute;background:#222c46}
.joy::before{width:1px;height:86%;left:50%;top:7%}.joy::after{height:1px;width:86%;top:50%;left:7%}
.knob{width:70px;height:70px;border-radius:50%;background:linear-gradient(135deg,#38bdf8,#1d4ed8);border:2px solid #bae6fd;position:absolute;left:50%;top:50%;transform:translate(-50%,-50%);box-shadow:0 6px 18px rgba(0,0,0,.6);pointer-events:none}
.bar-row{display:grid;grid-template-columns:76px 1fr 38px;align-items:center;gap:8px;margin-bottom:6px;font-size:12px}
.trk{height:8px;background:#0c101b;border-radius:999px;overflow:hidden;border:1px solid #20273a}
.fil{height:100%;background:var(--acc);transition:width .18s}
.touch-pad{background:#0c101b;border:1px solid var(--line);border-radius:12px;padding:8px;text-align:center}
.touch-pad.hit{border-color:var(--pink);background:#251226}
.touch-pad .nm{font-size:11px;color:var(--mut)}.touch-pad .vl{font-size:16px;font-weight:800;margin:2px 0}
.mono{font-family:ui-monospace,SFMono-Regular,Menlo,monospace;font-size:11px;background:#0b0e17;border:1px solid var(--line);border-radius:10px;padding:8px;max-height:170px;overflow:auto;white-space:pre-wrap;color:#b8c4e0}
.stat-mini{display:flex;flex-wrap:wrap;gap:6px;font-size:11px;color:var(--mut);margin-top:8px}
.stat-mini span{background:#0c101b;border:1px solid var(--line);padding:3px 7px;border-radius:7px}
label.fld{display:block;font-size:11px;color:var(--mut);margin:7px 0 3px}
</style>
</head>
<body>
<div class="wrap">
  <div class="top">
    <div class="brand">
      <h1 id="rName">NobyOS 2.0</h1>
      <span class="badge" id="modeBadge">COMPANION</span>
      <span class="badge" id="moodBadge">CURIOUS</span>
    </div>
    <span class="badge" id="wsBadge">CONNECTING</span>
  </div>

  <div class="tabs">
    <button class="tab act" onclick="showTab(0,this)">Cockpit</button>
    <button class="tab" onclick="showTab(1,this)">Modes</button>
    <button class="tab" onclick="showTab(2,this)">Studio</button>
    <button class="tab" onclick="showTab(3,this)">Brain</button>
    <button class="tab" onclick="showTab(4,this)">Setup</button>
  </div>

  <!-- TAB 0: COCKPIT -->
  <div class="pane act" id="p0">
    <div class="card">
      <div class="ct"><span>Live OLED Mirror (128x64)</span><span id="fpsLbl">-- FPS</span></div>
      <div class="oled-box">
        <canvas id="oled" width="256" height="128"></canvas>
        <div class="oled-bar">
          <button class="pill act" onclick="sendCmd({cmd:'page',v:0})">Face</button>
          <button class="pill" onclick="sendCmd({cmd:'page',v:1})">Net</button>
          <button class="pill" onclick="sendCmd({cmd:'page',v:2})">Brain</button>
          <button class="pill" onclick="sendCmd({cmd:'page',v:3})">I/O</button>
          <button class="pill" onclick="sendCmd({cmd:'page',v:4})">Menu</button>
        </div>
      </div>
    </div>

    <div class="card">
      <div class="ct"><span>Ask Noby (Groq · qwen3.8-27b)</span><span class="badge" id="aiBadge">OFFLINE</span></div>
      <div class="mono" id="aiLog" style="max-height:110px;margin-bottom:7px">Connect Noby to home Wi-Fi in Setup to chat with Groq AI.</div>
      <div class="row" style="margin-bottom:6px">
        <input id="askTxt" maxlength="150" placeholder="Ask anything or give a physical command..." onkeydown="if(event.key==='Enter')sendAsk()">
        <button class="btn b-pur" style="max-width:74px" onclick="sendAsk()">Ask</button>
      </div>
      <div class="oled-bar" style="margin-top:0">
        <button class="pill" onclick="quickAsk('Say hi and do a cute dance!')">Dance & Hi</button>
        <button class="pill" onclick="quickAsk('How are you feeling right now?')">Mood Check</button>
        <button class="pill" onclick="quickAsk('Tell me a tiny 1-line robot joke!')">Joke</button>
      </div>
    </div>

    <div class="card">
      <div class="ct"><span>OLED Text Messenger & Voice</span></div>
      <div class="row" style="margin-bottom:7px">
        <input id="sayTxt" maxlength="56" placeholder="Type text for Noby's OLED screen...">
        <select id="sayFace" style="max-width:118px">
          <option value="255">Keep Face</option>
          <option value="1">Happy</option><option value="14">Excited</option>
          <option value="6">Love</option><option value="4">Surprised</option>
          <option value="2">Angry</option><option value="3">Sad</option>
          <option value="7">Wink</option><option value="9">Cool</option>
          <option value="17">Alert!</option>
        </select>
        <button class="btn b-acc" style="max-width:74px" onclick="sendSay()">Say</button>
      </div>
      <div class="grid4">
        <button class="btn b-ok" onclick="sendCmd({cmd:'pet'})">Pet</button>
        <button class="btn b-pur" onclick="sendCmd({cmd:'tickle'})">Tickle</button>
        <button class="btn b-acc" onclick="sendCmd({cmd:'blink'})">Blink</button>
        <button class="btn b-gry" onclick="sendCmd({cmd:'beep'})">Chirp</button>
      </div>
      <div class="grid4" style="margin-top:6px">
        <button class="btn b-pnk" onclick="sendCmd({cmd:'rtttl',text:'happy'})">Song 1</button>
        <button class="btn b-amb" onclick="sendCmd({cmd:'rtttl',text:'fanfare'})">Fanfare</button>
        <button class="btn b-gry" onclick="sendCmd({cmd:'led',v:0})">LED D2</button>
        <button class="btn b-pnk" onclick="sendCmd({cmd:'led',v:1})">Pink D12</button>
      </div>
    </div>

    <div class="card">
      <div class="ct"><span>Precision Drive (WebSocket Deadman Safe)</span><span id="motLbl">L:0 R:0</span></div>
      <div class="joy-wrap">
        <div class="joy" id="joy"><div class="knob" id="knob"></div></div>
      </div>
      <button class="btn b-bad" style="width:100%;margin-top:8px" onclick="eStop()">EMERGENCY STOP</button>
    </div>

    <div class="card">
      <div class="ct"><span>Quick Expressions</span></div>
      <div class="grid4">
        <button class="btn b-ok" onclick="fc(1)">Happy</button>
        <button class="btn b-amb" onclick="fc(14)">Excited</button>
        <button class="btn b-pnk" onclick="fc(6)">Love</button>
        <button class="btn b-acc" onclick="fc(7)">Wink</button>
        <button class="btn b-pur" onclick="fc(10)">Cute</button>
        <button class="btn b-gry" onclick="fc(9)">Cool</button>
        <button class="btn b-bad" onclick="fc(2)">Angry</button>
        <button class="btn b-gry" onclick="fc(8)">Sleepy</button>
      </div>
    </div>
  </div>

  <!-- TAB 1: MODES & TOUCH -->
  <div class="pane" id="p1">
    <div class="card">
      <div class="ct"><span>Robot Operating Mode</span></div>
      <div class="grid2">
        <button class="btn b-acc" onclick="setMode(0)">Companion AI</button>
        <button class="btn b-ok" onclick="setMode(1)">Explorer Roam</button>
        <button class="btn b-bad" onclick="setMode(2)">Sentry Guard</button>
        <button class="btn b-pur" onclick="setMode(3)">Touch Game</button>
      </div>
      <div class="stat-mini">
        <span>Game Score: <b id="gSc">0</b></span>
        <span>Best Score: <b id="gHi">0</b></span>
        <span>Sentry Alerts: <b id="sntCnt">0</b></span>
      </div>
    </div>

    <div class="card">
      <div class="ct"><span>Live Capacitive Touch Plates</span><button class="pill" onclick="sendCmd({cmd:'cal'})">Calibrate</button></div>
      <div class="grid2" id="touchGrid">
        <div class="touch-pad" id="tp0"><div class="nm">T0 · Top (D15)</div><div class="vl" id="tv0">--</div></div>
        <div class="touch-pad" id="tp1"><div class="nm">T1 · Left (D33)</div><div class="vl" id="tv1">--</div></div>
        <div class="touch-pad" id="tp2"><div class="nm">T2 · Right (D32)</div><div class="vl" id="tv2">--</div></div>
        <div class="touch-pad" id="tp3"><div class="nm">T3 · Back (D4)</div><div class="vl" id="tv3">--</div></div>
      </div>
      <div class="stat-mini"><span>Triple-tap D4 on robot to open physical OLED menu!</span></div>
    </div>
  </div>

  <!-- TAB 2: STUDIO -->
  <div class="pane" id="p2">
    <div class="card">
      <div class="ct"><span>AI Choreography Generator (Groq)</span></div>
      <div class="row">
        <input id="aiMacroTxt" maxlength="150" placeholder="Describe a dance, patrol, or reaction..." onkeydown="if(event.key==='Enter')genAiMacro()">
        <button class="btn b-pur" style="max-width:110px" onclick="genAiMacro()">Build & Run</button>
      </div>
      <div id="aiMacroSt" style="font-size:11px;color:var(--mut);margin-top:5px">Creates & saves a LittleFS macro automatically when Wi-Fi STA is online.</div>
    </div>
    <div class="card">
      <div class="ct"><span>Saved Flash Macros (LittleFS)</span><button class="pill" onclick="loadMacros()">Refresh</button></div>
      <div id="macroList" style="display:flex;flex-direction:column;gap:6px"></div>
    </div>
    <div class="card">
      <div class="ct"><span>Choreography Builder</span></div>
      <div class="row" style="margin-bottom:6px">
        <input id="mName" value="my_routine" placeholder="macro_name">
        <label style="max-width:84px;font-size:12px;display:flex;align-items:center;gap:4px"><input type="checkbox" id="mLoop" style="width:auto"> Loop</label>
      </div>
      <div id="stepRows"></div>
      <div class="grid3" style="margin-top:8px">
        <button class="btn b-gry" onclick="addStepRow()">+ Step</button>
        <button class="btn b-ok" onclick="saveMacro()">Save Flash</button>
        <button class="btn b-acc" onclick="runDraftMacro()">Test Run</button>
      </div>
      <div id="mStatus" style="font-size:12px;color:var(--ok);margin-top:6px"></div>
    </div>
  </div>

  <!-- TAB 3: BRAIN & LOG -->
  <div class="pane" id="p3">
    <div class="card">
      <div class="ct"><span>Emotional State</span><span id="lrnWhy">idle</span></div>
      <div id="emoBars"></div>
      <div class="grid2" style="margin-top:8px">
        <button class="btn b-ok" onclick="sendCmd({cmd:'reward',f:1.0})">Reward Good (+1)</button>
        <button class="btn b-bad" onclick="sendCmd({cmd:'reward',f:-1.0})">Discourage (-1)</button>
      </div>
    </div>
    <div class="card">
      <div class="ct"><span>Contextual Bandit Probabilities</span><span id="trnSteps">0 steps</span></div>
      <div id="actBars"></div>
      <div class="grid2" style="margin-top:8px">
        <button class="btn b-pur" onclick="window.open('/api/v1/export')">Export JSON</button>
        <button class="btn b-bad" onclick="resetBrain()">Reset Brain</button>
      </div>
    </div>
    <div class="card">
      <div class="ct"><span>Persistent Journal</span><button class="pill" onclick="loadJournal()">Refresh</button></div>
      <div class="mono" id="jLog">Loading...</div>
    </div>
  </div>

  <!-- TAB 4: SETUP & OTA -->
  <div class="pane" id="p4">
    <div class="card">
      <div class="ct"><span>Motor, Touch & OLED Tuning</span></div>
      <label class="fld">Robot Name</label><input id="cName">
      <div class="grid2">
        <div><label class="fld">Left Min PWM</label><input type="number" id="cMinA" min="0" max="140"></div>
        <div><label class="fld">Right Min PWM</label><input type="number" id="cMinB" min="0" max="140"></div>
        <div><label class="fld">Left Trim (%)</label><input type="number" id="cTrA" min="-30" max="30"></div>
        <div><label class="fld">Right Trim (%)</label><input type="number" id="cTrB" min="-30" max="30"></div>
        <div><label class="fld">Max Speed (%)</label><input type="number" id="cSpd" min="25" max="100"></div>
        <div><label class="fld">Touch Sens (%)</label><input type="number" id="cTouch" min="48" max="92"></div>
        <div><label class="fld">Buzzer Vol (%)</label><input type="number" id="cVol" min="10" max="100"></div>
        <div><label class="fld">Sleep (min)</label><input type="number" id="cSlp" min="1" max="30"></div>
      </div>
      <div class="grid2" style="margin-top:8px;font-size:12px">
        <label style="display:flex;gap:6px;align-items:center"><input type="checkbox" id="cInv" style="width:auto"> Invert Motors</label>
        <label style="display:flex;gap:6px;align-items:center"><input type="checkbox" id="cHud" style="width:auto"> OLED Small HUD</label>
        <label style="display:flex;gap:6px;align-items:center"><input type="checkbox" id="cBuz" style="width:auto"> Buzzer Enabled</label>
        <label style="display:flex;gap:6px;align-items:center"><input type="checkbox" id="cAuto" style="width:auto"> Autonomous AI</label>
      </div>
      <label class="fld">Home Wi-Fi SSID (optional STA + noby.local)</label><input id="cStaSsid" placeholder="Leave blank for AP only">
      <label class="fld">Home Wi-Fi Password</label><input type="password" id="cStaPass" placeholder="Unchanged if ********">
      <div class="grid2" style="margin-top:8px;font-size:12px">
        <label style="display:flex;gap:6px;align-items:center"><input type="checkbox" id="cGroqEn" style="width:auto"> Groq AI Enabled</label>
        <label style="display:flex;gap:6px;align-items:center"><input type="checkbox" id="cGroqAuto" style="width:auto"> AI Auto-Thoughts</label>
      </div>
      <label class="fld">Groq Model ID</label><input id="cGroqModel" placeholder="qwen/qwen3.8-27b">
      <label class="fld">Groq API Key</label><input type="password" id="cGroqKey" placeholder="Unchanged if ********">
      <button class="btn b-ok" style="width:100%;margin-top:10px" onclick="saveConfig()">Save Config to LittleFS</button>
      <div id="cfgMsg" style="font-size:12px;color:var(--ok);margin-top:6px"></div>
    </div>

    <div class="card">
      <div class="ct"><span>Wireless Firmware OTA Update</span></div>
      <input type="file" id="otaFile" accept=".bin">
      <button class="btn b-amb" style="width:100%;margin-top:8px" onclick="uploadOta()">Flash Firmware (.bin)</button>
      <div id="otaMsg" style="font-size:12px;color:var(--warn);margin-top:6px"></div>
    </div>
  </div>
</div>

<script>
const MODES=['COMPANION','EXPLORER','SENTRY','GAME','MACRO'];
const MOODS=['EUPHORIC','HAPPY','PLAYFUL','CURIOUS','CONTENT','CALM','BORED','LONELY','ANXIOUS','JEALOUS','ANGRY','SCARED','SAD','SLEEPY','DREAMING','SURPRISED'];
const FACES=['NEUTRAL','HAPPY','ANGRY','SAD','SURPRISED','BLINK','LOVE','WINK','SLEEPY','COOL','CUTE','SCARED','DREAMING','SUSPICIOUS','EXCITED','POUT','AWAKE','ALERT'];
const ACTS=['explore','nudge','spin','dance','peek','purr','chirp','retreat'];
let ws=null,lastSnap=null,active=false,cx=0,cy=0,rad=80,lastDrive=0,lastAiId=0;

function showTab(i,btn){
  document.querySelectorAll('.pane').forEach((e,idx)=>e.classList.toggle('act',idx===i));
  document.querySelectorAll('.tab').forEach(b=>b.classList.remove('act'));
  btn.classList.add('act');
  if(i===2) loadMacros();
  if(i===3) loadJournal();
  if(i===4) loadConfig();
}

function connectWs(){
  const b=document.getElementById('wsBadge');
  try{
    ws=new WebSocket('ws://'+location.hostname+':81/');
    ws.onopen=()=>{b.textContent='WS LIVE';b.className='badge ok'};
    ws.onclose=()=>{b.textContent='RECONNECT';b.className='badge bad';setTimeout(connectWs,1500)};
    ws.onmessage=(ev)=>{try{renderTelemetry(JSON.parse(ev.data))}catch(e){}};
  }catch(e){b.textContent='HTTP';setTimeout(connectWs,2000)}
}

function sendCmd(obj){
  if(ws && ws.readyState===1){ws.send(JSON.stringify(obj));return;}
  if(obj.cmd==='drive') fetch('/api/drive?x='+obj.x+'&y='+obj.y);
  else if(obj.cmd==='stop') fetch('/api/stop');
  else if(obj.cmd==='say') fetch('/api/v1/say?text='+encodeURIComponent(obj.text)+'&face='+(obj.face??255));
  else if(obj.cmd==='mode') fetch('/api/v1/mode?m='+obj.v);
  else if(obj.cmd==='reward') fetch('/api/v1/reward?r='+obj.f);
  else if(obj.cmd==='pet') fetch('/api/pet');
  else if(obj.cmd==='tickle') fetch('/api/tickle');
  else if(obj.cmd==='blink') fetch('/api/blink');
  else if(obj.cmd==='beep') fetch('/api/beep');
  else if(obj.cmd==='cal') fetch('/api/calibrate');
}
function fc(f){sendCmd({cmd:'face',v:f,ms:2200})}
function setMode(m){sendCmd({cmd:'mode',v:m})}
function sendSay(){
  const t=document.getElementById('sayTxt').value.trim();
  const f=parseInt(document.getElementById('sayFace').value,10);
  if(t) sendCmd({cmd:'say',text:t,face:f,ms:3200});
}
function appendAiLog(who,txt){
  const el=document.getElementById('aiLog');
  if(el.textContent.startsWith('Connect Noby')) el.textContent='';
  el.textContent+=(el.textContent?'\n':'')+who+': '+txt;
  el.scrollTop=el.scrollHeight;
}
function sendAsk(){
  const inp=document.getElementById('askTxt');
  const q=inp.value.trim();if(!q)return;
  inp.value='';
  appendAiLog('You',q);
  if(ws&&ws.readyState===1) ws.send(JSON.stringify({cmd:'ask',text:q}));
  else fetch('/api/v1/ai/ask?q='+encodeURIComponent(q));
}
function quickAsk(q){document.getElementById('askTxt').value=q;sendAsk();}
function genAiMacro(){
  const inp=document.getElementById('aiMacroTxt');
  const d=inp.value.trim();if(!d)return;
  document.getElementById('aiMacroSt').textContent='Generating with Groq qwen3.8-27b...';
  if(ws&&ws.readyState===1) ws.send(JSON.stringify({cmd:'ai_macro',text:d}));
  else fetch('/api/v1/ai/macro?desc='+encodeURIComponent(d));
  setTimeout(loadMacros,2200);
}
function eStop(){resetKnob();sendCmd({cmd:'stop'})}

// Joystick
const J=document.getElementById('joy'),K=document.getElementById('knob');
function joyLayout(){const r=J.getBoundingClientRect();cx=r.left+r.width/2;cy=r.top+r.height/2;rad=r.width/2-35}
function setKnob(dx,dy){
  const nx=Math.max(-rad,Math.min(rad,dx)),ny=Math.max(-rad,Math.min(rad,dy));
  K.style.left=(50+(nx/(rad*2))*100)+'%';K.style.top=(50+(ny/(rad*2))*100)+'%';
  return{x:Math.round((nx/rad)*100),y:Math.round((-ny/rad)*100)};
}
function resetKnob(){K.style.left='50%';K.style.top='50%'}
function pushDrive(x,y){const n=Date.now();if(n-lastDrive<40)return;lastDrive=n;sendCmd({cmd:'drive',x,y})}
J.addEventListener('pointerdown',e=>{active=true;J.setPointerCapture(e.pointerId);joyLayout();const d=setKnob(e.clientX-cx,e.clientY-cy);pushDrive(d.x,d.y);e.preventDefault()});
J.addEventListener('pointermove',e=>{if(!active)return;const d=setKnob(e.clientX-cx,e.clientY-cy);pushDrive(d.x,d.y);e.preventDefault()});
J.addEventListener('pointerup',()=>{if(!active)return;active=false;resetKnob();sendCmd({cmd:'stop'})});
J.addEventListener('pointercancel',()=>{active=false;resetKnob();sendCmd({cmd:'stop'})});
setInterval(()=>{if(active){const rx=(parseFloat(K.style.left)-50)/50*100,ry=-(parseFloat(K.style.top)-50)/50*100;sendCmd({cmd:'drive',x:Math.round(rx),y:Math.round(ry)})}},180);

// Mini-OLED 256x128 mirror renderer
function drawOledMirror(s){
  const c=document.getElementById('oled'),ctx=c.getContext('2d');
  ctx.fillStyle='#000';ctx.fillRect(0,0,256,128);
  ctx.fillStyle='#e2f2ff';ctx.strokeStyle='#e2f2ff';ctx.lineWidth=2;
  ctx.font='bold 14px monospace';
  ctx.fillText(MODES[s.m].slice(0,3)+' '+MOODS[s.mood],4,15);
  ctx.beginPath();ctx.moveTo(0,20);ctx.lineTo(256,20);ctx.stroke();
  const face=FACES[s.face]||'NEUTRAL',txt=s.txt||'';
  const cy=txt?60:72;
  if(face==='HAPPY'){
    ctx.lineWidth=5;[66,190].forEach(ex=>{ctx.beginPath();ctx.arc(ex,cy+8,22,Math.PI,0);ctx.stroke()});
  }else if(face==='LOVE'){
    ctx.font='38px sans-serif';ctx.fillText('❤',48,cy+14);ctx.fillText('❤',172,cy+14);
  }else if(face==='BLINK'||face==='SLEEPY'||face==='DREAMING'){
    ctx.fillRect(36,cy-4,60,8);ctx.fillRect(160,cy-4,60,8);
  }else{
    ctx.fillRect(32,cy-24,68,48);ctx.fillRect(156,cy-24,68,48);
    ctx.fillStyle='#000';ctx.beginPath();ctx.arc(66,cy,12,0,6.28);ctx.arc(190,cy,12,0,6.28);ctx.fill();
    ctx.fillStyle='#fff';ctx.beginPath();ctx.arc(61,cy-5,4,0,6.28);ctx.arc(185,cy-5,4,0,6.28);ctx.fill();
  }
  if(txt){
    ctx.fillStyle='#000';ctx.fillRect(4,94,248,30);
    ctx.strokeStyle='#e2f2ff';ctx.lineWidth=2;ctx.strokeRect(4,94,248,30);
    ctx.fillStyle='#fff';ctx.font='bold 15px monospace';ctx.fillText(txt.slice(0,24),12,114);
  }
}

function renderTelemetry(s){
  lastSnap=s;
  document.getElementById('modeBadge').textContent=MODES[s.m]||'COMPANION';
  document.getElementById('moodBadge').textContent=MOODS[s.mood]||'CALM';
  document.getElementById('fpsLbl').textContent=(s.fps||0)+' FPS · '+(s.heap||0)+'KB';
  document.getElementById('motLbl').textContent='L:'+s.lc+' R:'+s.rc;
  document.getElementById('gSc').textContent=s.gSc||0;
  document.getElementById('gHi').textContent=s.gHi||0;
  document.getElementById('sntCnt').textContent=s.snt||0;
  document.getElementById('lrnWhy').textContent=s.why||'idle';
  document.getElementById('trnSteps').textContent=(s.steps||0)+' steps';
  const ab=document.getElementById('aiBadge');
  if(s.aiB){ab.textContent='THINKING...';ab.className='badge';}
  else if(s.aiR){ab.textContent=s.aiSt||'READY';ab.className='badge ok';}
  else{ab.textContent=s.aiSt||'OFFLINE';ab.className='badge bad';}
  if(s.aiId && s.aiId!==lastAiId){
    lastAiId=s.aiId;
    if(s.aiTxt) appendAiLog('Noby',s.aiTxt);
    if(s.aiTxt && s.aiTxt.startsWith('AI Macro')){
      document.getElementById('aiMacroSt').textContent=s.aiTxt;
      loadMacros();
    }
  }

  document.querySelectorAll('.oled-bar .pill').forEach((p,idx)=>p.classList.toggle('act',idx===s.pg));
  for(let i=0;i<4;i++){
    document.getElementById('tp'+i).classList.toggle('hit',!!(s.ta&&s.ta[i]));
    document.getElementById('tv'+i).textContent=(s.tr?s.tr[i]:0)+' ('+(s.ti?s.ti[i]:0)+'%)';
  }
  const emoNames=['Happiness','Curiosity','Energy','Affection','Anger','Fear','Boredom','Loneliness'];
  const emoColors=['#4ade80','#a78bfa','#38bdf8','#f472b6','#f87171','#fbbf24','#94a3b8','#818cf8'];
  let eh='';
  (s.emo||[]).forEach((v,idx)=>{
    const pct=Math.round(v*100);
    eh+=`<div class="bar-row"><span>${emoNames[idx]}</span><div class="trk"><div class="fil" style="width:${pct}%;background:${emoColors[idx]}"></div></div><span>${pct}%</span></div>`;
  });
  document.getElementById('emoBars').innerHTML=eh;

  let ah='';
  (s.probs||[]).forEach((v,idx)=>{
    const pct=Math.round(v*100);
    ah+=`<div class="bar-row"><span>${ACTS[idx]}</span><div class="trk"><div class="fil" style="width:${pct}%;background:#a78bfa"></div></div><span>${pct}%</span></div>`;
  });
  document.getElementById('actBars').innerHTML=ah;
  drawOledMirror(s);
}

// Macros Studio
let draftSteps=[{l:50,r:50,ms:400,f:1,s:2,led:3,t:'Go!'},{l:60,r:-60,ms:400,f:14,s:5,led:3,t:'Spin!'}];
function renderDraftSteps(){
  let h='';
  draftSteps.forEach((st,i)=>{
    h+=`<div class="row" style="margin-bottom:5px">
      <input type="number" value="${st.l}" onchange="draftSteps[${i}].l=+this.value" title="Left %">
      <input type="number" value="${st.r}" onchange="draftSteps[${i}].r=+this.value" title="Right %">
      <input type="number" value="${st.ms}" onchange="draftSteps[${i}].ms=+this.value" title="ms">
      <input value="${st.t}" maxlength="18" onchange="draftSteps[${i}].t=this.value" placeholder="OLED text">
      <button class="pill" onclick="draftSteps.splice(${i},1);renderDraftSteps()">x</button>
    </div>`;
  });
  document.getElementById('stepRows').innerHTML=h;
}
function addStepRow(){if(draftSteps.length<16){draftSteps.push({l:0,r:0,ms:350,f:0,s:0,led:1,t:''});renderDraftSteps()}}
async function loadMacros(){
  const r=await fetch('/api/v1/macros');const d=await r.json();
  const el=document.getElementById('macroList');
  el.innerHTML=(d.macros||[]).map(n=>`<div class="row"><span style="font-size:13px;font-weight:700">${n}</span><button class="pill act" onclick="fetch('/api/v1/macro/run?name='+encodeURIComponent('${n}'))">Run</button><button class="pill" onclick="fetch('/api/v1/macro/run?loop=1&name='+encodeURIComponent('${n}'))">Loop</button><button class="pill" onclick="delMacro('${n}')">Del</button></div>`).join('')||'No macros saved';
}
async function delMacro(n){await fetch('/api/v1/macros?name='+encodeURIComponent(n),{method:'DELETE'});loadMacros()}
async function saveMacro(){
  const body={name:document.getElementById('mName').value||'custom',loop:document.getElementById('mLoop').checked,steps:draftSteps};
  const r=await fetch('/api/v1/macros',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  document.getElementById('mStatus').textContent=r.ok?'Saved to LittleFS!':'Save failed';
  loadMacros();
}
async function runDraftMacro(){await saveMacro();fetch('/api/v1/macro/run?name='+encodeURIComponent(document.getElementById('mName').value||'custom'))}

async function loadJournal(){const r=await fetch('/api/v1/journal');document.getElementById('jLog').textContent=(await r.text())||'(empty)'}
async function resetBrain(){if(confirm('Erase learned RL policy & stats?')){await fetch('/api/memory/reset');}}

async function loadConfig(){
  const c=await (await fetch('/api/v1/config')).json();
  document.getElementById('cName').value=c.robotName||'Noby';
  document.getElementById('cMinA').value=c.motorMinPwmA;
  document.getElementById('cMinB').value=c.motorMinPwmB;
  document.getElementById('cTrA').value=c.motorTrimA;
  document.getElementById('cTrB').value=c.motorTrimB;
  document.getElementById('cSpd').value=c.maxSpeedPct;
  document.getElementById('cTouch').value=c.touchSensPct;
  document.getElementById('cVol').value=c.buzzerVolume;
  document.getElementById('cSlp').value=c.screensaverMin;
  document.getElementById('cInv').checked=c.invertMotors;
  document.getElementById('cHud').checked=c.hudEnabled;
  document.getElementById('cBuz').checked=c.buzzerEnabled;
  document.getElementById('cAuto').checked=c.autoExplore;
  document.getElementById('cStaSsid').value=c.staSsid||'';
  document.getElementById('cStaPass').value=c.staPass||'';
  document.getElementById('cGroqEn').checked=c.groqEnabled!==false;
  document.getElementById('cGroqAuto').checked=c.groqAutoThought!==false;
  document.getElementById('cGroqModel').value=c.groqModel||'qwen/qwen3.8-27b';
  document.getElementById('cGroqKey').value=c.groqApiKey||'';
}
async function saveConfig(){
  const cfg={
    robotName:document.getElementById('cName').value,
    motorMinPwmA:+document.getElementById('cMinA').value,
    motorMinPwmB:+document.getElementById('cMinB').value,
    motorTrimA:+document.getElementById('cTrA').value,
    motorTrimB:+document.getElementById('cTrB').value,
    maxSpeedPct:+document.getElementById('cSpd').value,
    touchSensPct:+document.getElementById('cTouch').value,
    buzzerVolume:+document.getElementById('cVol').value,
    screensaverMin:+document.getElementById('cSlp').value,
    invertMotors:document.getElementById('cInv').checked,
    hudEnabled:document.getElementById('cHud').checked,
    buzzerEnabled:document.getElementById('cBuz').checked,
    autoExplore:document.getElementById('cAuto').checked,
    staSsid:document.getElementById('cStaSsid').value,
    staPass:document.getElementById('cStaPass').value,
    groqEnabled:document.getElementById('cGroqEn').checked,
    groqAutoThought:document.getElementById('cGroqAuto').checked,
    groqModel:document.getElementById('cGroqModel').value,
    groqApiKey:document.getElementById('cGroqKey').value
  };
  const r=await fetch('/api/v1/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(cfg)});
  document.getElementById('cfgMsg').textContent=r.ok?'Saved! (Wi-Fi changes apply immediately or on reboot)':'Save error';
}
async function uploadOta(){
  const f=document.getElementById('otaFile').files[0];if(!f)return;
  const fd=new FormData();fd.append('firmware',f);
  document.getElementById('otaMsg').textContent='Uploading & flashing...';
  const r=await fetch('/api/v1/ota',{method:'POST',body:fd});
  document.getElementById('otaMsg').textContent=await r.text();
}

renderDraftSteps();
connectWs();
</script>
</body>
</html>
)NOBYHTML";
