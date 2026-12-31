#pragma once

// ============================================================================
//  NobyOS 3.4.0 — Apple-Style Frosted-Glass Bento Cockpit (100% Offline PROGMEM)
// ============================================================================

#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>Noby</title>
<style>
:root{
  --bg:#090b10;--glass:rgba(24,28,38,.66);--glass2:rgba(16,19,27,.72);
  --bd:rgba(255,255,255,.09);--tx:#f5f7fa;--mut:#8e98a8;
  --blue:#0a84ff;--cyan:#5ac8fa;--grn:#30d158;--amb:#ffd60a;--red:#ff453a;--pink:#ff375f;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{
  margin:0;color:var(--tx);min-height:100vh;
  background:radial-gradient(900px 420px at 15% -10%,rgba(10,132,255,.18),transparent 65%),
             radial-gradient(700px 380px at 90% 0%,rgba(90,200,250,.12),transparent 60%),var(--bg);
  font-family:-apple-system,BlinkMacSystemFont,"SF Pro Display","SF Pro Text","Inter",system-ui,sans-serif;
  font-size:14px;-webkit-font-smoothing:antialiased;
}
header{
  position:sticky;top:0;z-index:20;
  background:rgba(10,12,18,.78);backdrop-filter:blur(24px);-webkit-backdrop-filter:blur(24px);
  border-bottom:1px solid var(--bd);padding:12px 16px;
  display:flex;align-items:center;justify-content:space-between;gap:10px;
}
.brand{font-weight:700;font-size:17px;letter-spacing:-.02em;display:flex;align-items:center;gap:9px}
.dot{width:8px;height:8px;border-radius:50%;background:var(--red);transition:.25s}
.dot.ok{background:var(--grn);box-shadow:0 0 10px rgba(48,209,88,.8)}
.hdr-r{display:flex;gap:7px;align-items:center;font-size:12px;color:var(--mut)}
.chip{padding:4px 10px;border-radius:99px;background:rgba(255,255,255,.06);border:1px solid var(--bd);font-variant-numeric:tabular-nums;color:var(--tx)}
.seg-wrap{max-width:780px;margin:14px auto 0;padding:0 14px}
nav{
  display:flex;gap:4px;padding:4px;border-radius:14px;
  background:rgba(255,255,255,.05);border:1px solid var(--bd);overflow-x:auto;
}
nav button{
  flex:1;min-width:68px;border:0;background:transparent;color:var(--mut);
  padding:8px 10px;border-radius:10px;font-weight:600;font-size:13px;cursor:pointer;
  transition:background .18s,color .18s;white-space:nowrap;
}
nav button.act{background:rgba(255,255,255,.14);color:#fff;box-shadow:0 2px 10px rgba(0,0,0,.35)}
main{max-width:780px;margin:0 auto;padding:14px}
section{display:none;animation:fade .2s ease}
section.act{display:block}
@keyframes fade{from{opacity:.4;transform:translateY(4px)}to{opacity:1;transform:none}}
.card{
  background:var(--glass);backdrop-filter:blur(22px);-webkit-backdrop-filter:blur(22px);
  border:1px solid var(--bd);border-radius:20px;padding:16px;margin-bottom:14px;
  box-shadow:0 10px 30px rgba(0,0,0,.28);
}
.card h3{margin:0 0 12px;font-size:12px;font-weight:600;letter-spacing:.06em;text-transform:uppercase;color:var(--mut);display:flex;justify-content:space-between;align-items:center}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin-bottom:10px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(135px,1fr));gap:10px}
.stat{background:var(--glass2);border:1px solid var(--bd);border-radius:14px;padding:11px 12px}
.stat .k{font-size:11px;color:var(--mut);font-weight:500}
.stat .v{font-size:20px;font-weight:700;margin-top:3px;letter-spacing:-.02em;font-variant-numeric:tabular-nums}
.btn{
  background:rgba(255,255,255,.08);color:var(--tx);border:1px solid var(--bd);
  border-radius:12px;padding:9px 14px;font-weight:600;font-size:13px;cursor:pointer;
  transition:transform .12s,background .15s;
}
.btn:hover{background:rgba(255,255,255,.13)}
.btn:active{transform:scale(.96)}
.btn.blue{background:var(--blue);border-color:transparent;color:#fff}
.btn.grn{background:rgba(48,209,88,.18);border-color:rgba(48,209,88,.45);color:#b7f7c6}
.btn.red{background:rgba(255,69,58,.18);border-color:rgba(255,69,58,.5);color:#ffd0cc}
.btn.pill{border-radius:99px;padding:7px 14px}
.btn.preset{flex:1;min-width:62px;padding:9px 6px;border-radius:12px;text-align:center}
.btn.preset.act{background:var(--blue);color:#fff;border-color:transparent}
.stop-big{width:100%;padding:14px;font-size:15px;font-weight:700;border-radius:15px;background:var(--red);color:#fff;border:0;letter-spacing:.03em;box-shadow:0 6px 20px rgba(255,69,58,.32)}
input,select{
  background:rgba(0,0,0,.35);color:var(--tx);border:1px solid var(--bd);
  border-radius:10px;padding:9px 11px;font-size:13px;outline:none;font-family:inherit;
}
input:focus,select:focus{border-color:var(--blue)}
input[type=range]{padding:0;flex:1;accent-color:var(--blue)}
.sw{position:relative;display:inline-flex;align-items:center;gap:10px;cursor:pointer;user-select:none}
.sw input{position:absolute;opacity:0;width:0;height:0}
.sw span.tk{width:44px;height:26px;background:rgba(255,255,255,.16);border-radius:99px;position:relative;transition:.2s;flex-shrink:0}
.sw span.tk::after{content:"";position:absolute;top:3px;left:3px;width:20px;height:20px;background:#fff;border-radius:50%;transition:.2s;box-shadow:0 2px 5px rgba(0,0,0,.35)}
.sw input:checked+span.tk{background:var(--grn)}
.sw input:checked+span.tk::after{transform:translateX(18px)}
.bigtime{font-size:48px;font-weight:700;letter-spacing:-.03em;font-variant-numeric:tabular-nums;text-align:center;margin:8px 0 4px}
.bigtime small{font-size:18px;color:var(--cyan);font-weight:600;margin-left:8px}
.joy-wrap{display:flex;flex-direction:column;align-items:center;gap:10px;padding:6px 0 12px}
#joy{width:214px;height:214px;border-radius:50%;background:radial-gradient(circle,rgba(40,48,64,.9) 0%,rgba(12,15,22,.95) 72%);border:1px solid rgba(255,255,255,.12);position:relative;touch-action:none;user-select:none;box-shadow:inset 0 4px 20px rgba(0,0,0,.5)}
#knob{width:68px;height:68px;border-radius:50%;background:radial-gradient(circle at 30% 25%,#64d2ff,#0a84ff);position:absolute;left:73px;top:73px;box-shadow:0 6px 22px rgba(10,132,255,.5);pointer-events:none}
.bars{display:grid;grid-template-columns:1fr 1fr;gap:10px;width:100%;max-width:260px}
.bar{height:6px;border-radius:99px;background:rgba(255,255,255,.1);overflow:hidden}
.bar i{display:block;height:100%;background:var(--cyan);width:0%;transition:width .08s}
.pbar{height:8px;border-radius:99px;background:rgba(255,255,255,.08);overflow:hidden;margin:10px 0 12px}
.pbar i{display:block;height:100%;background:linear-gradient(90deg,var(--blue),var(--cyan));width:100%;transition:width .25s}
.svgbox{background:rgba(0,0,0,.28);border:1px solid var(--bd);border-radius:14px;padding:8px;margin-top:10px}
svg.g{width:100%;height:78px;display:block}
.wifi-row{display:grid;grid-template-columns:1fr 1fr auto;gap:8px;align-items:center;margin-bottom:8px;padding:8px;border-radius:12px;background:rgba(0,0,0,.2);border:1px solid var(--bd)}
.alarm-row{display:flex;flex-wrap:wrap;gap:8px;align-items:center;padding:10px;border-radius:12px;background:rgba(0,0,0,.18);border:1px solid var(--bd);margin-bottom:8px}
.laps{max-height:210px;overflow-y:auto;margin-top:8px}
.lap-item{display:flex;justify-content:space-between;padding:8px 10px;border-bottom:1px solid rgba(255,255,255,.06);font-variant-numeric:tabular-nums;font-size:13px}
.plate{background:var(--glass2);border:1px solid var(--bd);border-radius:12px;padding:10px;text-align:center;font-size:12px;transition:.15s}
.plate.on{border-color:var(--blue);background:rgba(10,132,255,.2);color:#fff}
.toast{position:fixed;bottom:18px;left:50%;transform:translateX(-50%);background:rgba(28,32,42,.92);backdrop-filter:blur(16px);border:1px solid rgba(255,255,255,.15);color:#fff;padding:10px 18px;border-radius:99px;font-size:13px;font-weight:600;display:none;z-index:50;box-shadow:0 8px 28px rgba(0,0,0,.45)}
.mut{color:var(--mut);font-size:12px}
</style>
</head>
<body>
<header>
  <div class="brand"><span id="wsDot" class="dot"></span>Noby</div>
  <div class="hdr-r">
    <button id="pinBtn" class="chip" style="cursor:pointer;display:none" onclick="promptPin()">PIN</button>
    <span id="hdrBle" class="chip">BLE</span>
    <span id="hdrTime" class="chip">--:-- --</span>
    <span id="hdrCpu" class="chip">240 MHz</span>
  </div>
</header>

<div class="seg-wrap">
  <nav>
    <button class="act" data-t="drive">Drive</button>
    <button data-t="net">Network</button>
    <button data-t="clock">Clock</button>
    <button data-t="timer">Timers</button>
    <button data-t="sys">System</button>
    <button data-t="guide">Guide</button>
  </nav>
</div>

<main>
  <!-- DRIVE -->
  <section id="t-drive" class="act">
    <div class="card">
      <h3>Tank Joystick <span id="driveInfo" class="mut">L 0% · R 0%</span></h3>
      <div class="joy-wrap">
        <div id="joy"><div id="knob"></div></div>
        <div class="bars">
          <div><div class="mut" style="margin-bottom:4px">Left</div><div class="bar"><i id="barL"></i></div></div>
          <div><div class="mut" style="margin-bottom:4px">Right</div><div class="bar"><i id="barR"></i></div></div>
        </div>
      </div>
      <button class="stop-big" onclick="sendWs({c:'stop'})">EMERGENCY STOP</button>
    </div>

    <div class="card">
      <h3>Faces &amp; Expressions <span class="mut">Happy/Giggle/Love wiggle gently</span></h3>
      <div class="row">
        <button class="btn blue pill" onclick="sendWs({c:'face',v:1})">Happy</button>
        <button class="btn pill" onclick="sendWs({c:'face',v:2})">Giggle</button>
        <button class="btn pill" onclick="sendWs({c:'face',v:3})">Love</button>
        <button class="btn pill" onclick="sendWs({c:'face',v:4})">Wink</button>
        <button class="btn pill" onclick="sendWs({c:'face',v:7})">Curious</button>
        <button class="btn pill" onclick="sendWs({c:'face',v:8})">Surprised</button>
      </div>
      <div class="row">
        <button class="btn pill" onclick="sendWs({c:'say',t:'Hi!'})">Hi!</button>
        <button class="btn pill" onclick="sendWs({c:'say',t:'Meow~'})">Meow~</button>
        <button class="btn pill" onclick="sendWs({c:'say',t:'Hehe!'})">Hehe!</button>
        <button class="btn pill" onclick="sendWs({c:'say',t:'Anyone here?'})">Anyone?</button>
      </div>
      <div class="row" style="margin-bottom:0">
        <button class="btn pill" onclick="sendWs({c:'page',v:0})">Clock</button>
        <button class="btn pill" onclick="sendWs({c:'page',v:1})">Cat Eyes</button>
        <button class="btn pill" onclick="sendWs({c:'page',v:2})">Stopwatch</button>
        <button class="btn pill" onclick="sendWs({c:'page',v:3})">Timer</button>
        <button class="btn pill" onclick="sendWs({c:'page',v:4})">Network</button>
        <button class="btn pill" onclick="sendWs({c:'page',v:5})">Alarms</button>
      </div>
    </div>

    <div class="card">
      <h3>Touch Plates (Latest Mapping)</h3>
      <div class="grid" id="plates"></div>
    </div>
  </section>

  <!-- NETWORK -->
  <section id="t-net">
    <div class="card">
      <h3>Connected Network Health <span class="mut" id="spStat">Idle</span></h3>
      <div class="grid">
        <div class="stat"><div class="k">Network</div><div class="v" id="nSsid" style="font-size:16px">--</div></div>
        <div class="stat"><div class="k">IP Address</div><div class="v" id="nIp" style="font-size:15px">--</div></div>
        <div class="stat"><div class="k">Signal</div><div class="v" id="nRssi">--</div></div>
        <div class="stat"><div class="k">Gateway Ping</div><div class="v" id="pLast">--</div></div>
        <div class="stat"><div class="k">Download</div><div class="v" id="spDown">↓ --</div></div>
        <div class="stat"><div class="k">Upload</div><div class="v" id="spUp">↑ --</div></div>
      </div>
      <div class="row" style="margin-top:12px;margin-bottom:0">
        <button class="btn blue" onclick="sendWs({c:'speedwan'})">Run Speed Test</button>
        <button class="btn" id="lanSpdBtn" onclick="runLanSpeed()">LAN Speed Test</button>
        <span class="mut">Loss: <b id="pLoss">0%</b> · Avg: <b id="pAvg">--</b> · RAM only</span>
      </div>
      <div class="svgbox"><div class="mut" style="margin-bottom:4px">Router Ping History (RAM only · red bar = drop)</div><svg id="pingSvg" class="g" viewBox="0 0 320 78"></svg></div>
      <div class="svgbox"><div class="mut" style="margin-bottom:4px">Speed History (RAM only · cyan ↓ · green ↑)</div><svg id="spdSvg" class="g" viewBox="0 0 320 78"></svg></div>
    </div>

    <div class="card">
      <h3>Saved Wi-Fi Networks <span class="mut">Strongest first · auto-fallback</span></h3>
      <div id="wifiList"></div>
      <div class="row" style="margin-top:10px;margin-bottom:0">
        <button class="btn" onclick="addWifiRow()">+ Add Network</button>
        <button class="btn grn" onclick="saveWifi()">Save All</button>
        <button class="btn" onclick="scanWifi()">Scan Nearby</button>
        <button class="btn blue" onclick="sendWs({c:'connect'})">Reconnect</button>
        <button class="btn red" onclick="sendWs({c:'ap'})">Setup AP</button>
      </div>
      <div id="scanRes" style="margin-top:8px"></div>
    </div>
  </section>

  <!-- CLOCK -->
  <section id="t-clock">
    <div class="card">
      <h3>12-Hour Clock &amp; Drift-AI</h3>
      <div class="bigtime" id="clkHero">--:--:--<small>--</small></div>
      <div class="mut" style="text-align:center;margin-bottom:14px" id="clkDate">--</div>
      <div class="grid" style="margin-bottom:12px">
        <div class="stat"><div class="k">Source</div><div class="v" id="cSrc" style="font-size:15px">RTC</div></div>
        <div class="stat"><div class="k">Drift Scale</div><div class="v" id="cScale" style="font-size:15px">1.00000</div></div>
        <div class="stat"><div class="k">Last Error</div><div class="v" id="cErr" style="font-size:15px">0 ms</div></div>
        <div class="stat"><div class="k">NTP Syncs</div><div class="v" id="cSync">0</div></div>
      </div>
      <div class="row" style="margin-bottom:0">
        <input id="ntpSrv" placeholder="pool.ntp.org" style="flex:1">
        <select id="tzOff">
          <option value="19800">IST (+05:30)</option>
          <option value="0">UTC (+00:00)</option>
          <option value="28800">SGT (+08:00)</option>
          <option value="32400">JST (+09:00)</option>
          <option value="-18000">EST (-05:00)</option>
          <option value="-28800">PST (-08:00)</option>
          <option value="3600">CET (+01:00)</option>
        </select>
        <button class="btn blue" onclick="saveClockCfg()">Save &amp; Sync</button>
      </div>
    </div>

    <div class="card">
      <h3>Alarms (Wake &amp; Ring)</h3>
      <div id="alarmList"></div>
      <div class="row" style="margin-bottom:0">
        <button class="btn grn" onclick="saveAlarms()">Save Alarms</button>
        <button class="btn" onclick="sendWs({c:'alarmtest'})">Test Ring</button>
        <button class="btn red" onclick="sendWs({c:'alarmstop'})">Stop</button>
      </div>
    </div>
  </section>

  <!-- TIMERS -->
  <section id="t-timer">
    <div class="card">
      <h3>Countdown Timer <span class="mut" id="cdState">Ready</span></h3>
      <div class="bigtime" id="cdTime">00:05:00</div>
      <div class="pbar"><i id="cdBar"></i></div>
      <div class="row">
        <button class="btn preset" data-m="5" onclick="pickPreset(5)">5 min</button>
        <button class="btn preset" data-m="10" onclick="pickPreset(10)">10 min</button>
        <button class="btn preset" data-m="20" onclick="pickPreset(20)">20 min</button>
        <button class="btn preset" data-m="30" onclick="pickPreset(30)">30 min</button>
        <button class="btn preset" data-m="60" onclick="pickPreset(60)">1 hour</button>
      </div>
      <div class="row" style="justify-content:center">
        <input id="cdH" type="number" min="0" max="99" value="0" style="width:62px"><span class="mut">h</span>
        <input id="cdM" type="number" min="0" max="59" value="5" style="width:62px"><span class="mut">m</span>
        <input id="cdS" type="number" min="0" max="59" value="0" style="width:62px"><span class="mut">s</span>
        <button class="btn" onclick="setCd()">Custom</button>
      </div>
      <div class="row" style="justify-content:center;margin-bottom:0">
        <button class="btn blue pill" style="min-width:110px" onclick="sendWs({c:'cd_tog'})" id="cdBtn">Start</button>
        <button class="btn red pill" style="min-width:90px" onclick="sendWs({c:'cd_rst'})">Reset</button>
      </div>
    </div>

    <div class="card">
      <h3>Stopwatch <span class="mut">Lap buzz = 4 ms</span></h3>
      <div class="bigtime" id="swTime">00:00.0</div>
      <div class="row" style="justify-content:center">
        <button class="btn blue pill" style="min-width:96px" onclick="sendWs({c:'sw_tog'})" id="swBtn">Start</button>
        <button class="btn grn pill" style="min-width:86px" onclick="sendWs({c:'sw_lap'})">Lap</button>
        <button class="btn red pill" style="min-width:86px" onclick="sendWs({c:'sw_rst'})">Reset</button>
      </div>
      <div class="laps" id="lapList"></div>
    </div>
  </section>

  <!-- SYSTEM -->
  <section id="t-sys">
    <div class="card">
      <h3>Behavior &amp; Autonomous Roam <span class="mut" id="roamStat">0 / 24 today</span></h3>
      <div class="row" style="justify-content:space-between">
        <div><div>Autonomous Personality</div><div class="mut">Random cute faces &amp; OLED text when idle</div></div>
        <label class="sw"><input id="autoRoam" type="checkbox"><span class="tk"></span></label>
      </div>
      <div class="row" style="justify-content:space-between">
        <div><div>Allow Tank Movement</div><div class="mut">Stays inside 15–30 cm (off = stationary only)</div></div>
        <label class="sw"><input id="roamMove" type="checkbox"><span class="tk"></span></label>
      </div>
      <div class="row" style="justify-content:space-between">
        <div><div>Happy Wiggle</div><div class="mut">Gentle wiggle on Happy/Giggle/Love (touch or web)</div></div>
        <label class="sw"><input id="happyWig" type="checkbox"><span class="tk"></span></label>
      </div>
      <div class="row" style="justify-content:space-between">
        <div><div>Autonomous Buzzer</div><div class="mut">Off by default (silent idle wake)</div></div>
        <label class="sw"><input id="roamBuz" type="checkbox"><span class="tk"></span></label>
      </div>
      <div class="row"><span style="width:130px" class="mut">Check-in Every</span>
        <select id="roamInt" style="flex:1">
          <option value="1">1 min</option>
          <option value="5">5 min</option>
          <option value="15">15 min</option>
          <option value="30">30 min</option>
          <option value="60">1 hour</option>
          <option value="120">2 hours</option>
        </select>
      </div>
      <div class="row" style="margin-bottom:0"><span style="width:130px" class="mut">Max Moves / Day</span>
        <input id="roamMax" type="number" min="0" max="200" style="width:86px">
        <span class="mut">0 = never move</span>
      </div>
    </div>

    <div class="card">
      <h3>Customization, LEDs &amp; Power</h3>
      <div class="row"><span style="width:130px" class="mut">Robot Name</span><input id="robName" style="flex:1"></div>
      <div class="row"><span style="width:130px" class="mut">Setup AP SSID</span><input id="apSsid" style="flex:1"></div>
      <div class="row"><span style="width:130px" class="mut">AP Password</span><input id="apPass" type="password" placeholder="Leave blank to keep current (min 8 chars)" style="flex:1"></div>
      <div class="row" style="justify-content:space-between">
        <div><div>Always-On Bluetooth (BLE NUS)</div><div class="mut">Runs alongside Wi-Fi (huge_app 3 MB partition)</div></div>
        <label class="sw"><input id="bleOn" type="checkbox"><span class="tk"></span></label>
      </div>
      <div class="row" style="justify-content:space-between">
        <div><div>Pink LED on Touch</div><div class="mut">Flashes GPIO 12 whenever any plate is touched</div></div>
        <label class="sw"><input id="pinkTouch" type="checkbox"><span class="tk"></span></label>
      </div>
      <div class="row" style="justify-content:space-between">
        <div><div>UI Buzzer</div><div class="mut">Off by default · lap 4 ms &amp; alarms always work</div></div>
        <label class="sw"><input id="buzOn" type="checkbox"><span class="tk"></span></label>
      </div>
      <div class="row" style="justify-content:space-between">
        <div><div>Boot Straight to Eyes</div><div class="mut">Off = 5s 12h Clock splash then Cat Eyes</div></div>
        <label class="sw"><input id="bootEyes" type="checkbox"><span class="tk"></span></label>
      </div>
      <div class="row" style="justify-content:space-between">
        <div><div>Invert Motors</div><div class="mut">Flip forward/reverse polarity</div></div>
        <label class="sw"><input id="invMot" type="checkbox"><span class="tk"></span></label>
      </div>
      <div class="row"><span style="width:130px" class="mut">Sleep Timeout</span>
        <input id="sleepSec" type="number" min="0" max="3600" style="width:86px">
        <button class="btn pill" onclick="$('sleepSec').value=0">Never</button>
        <button class="btn pill" onclick="$('sleepSec').value=60">60s</button>
        <button class="btn pill" onclick="$('sleepSec').value=300">5m</button>
      </div>
      <div class="row"><span style="width:130px" class="mut">OLED Contrast</span><input id="contrast" type="range" min="25" max="255"><span id="cVal" style="width:30px;text-align:right">184</span></div>
      <div class="row"><span style="width:130px" class="mut">Touch Sens %</span><input id="touchSens" type="range" min="55" max="93"><span id="tVal" style="width:30px;text-align:right">84</span></div>
      <div class="row"><span style="width:130px" class="mut">Max Speed %</span><input id="maxSpd" type="range" min="30" max="100"><span id="mVal" style="width:30px;text-align:right">90</span></div>
      <div class="row" style="margin-bottom:0">
        <button class="btn grn" onclick="saveSys()">Save All Settings</button>
        <button class="btn" onclick="sendWs({c:'cal'})">Calibrate Touch</button>
        <button class="btn red" onclick="sendWs({c:'sleep'})">Sleep Now</button>
      </div>
      <div class="row" style="margin-top:8px;margin-bottom:0">
        <button class="btn red" onclick="rotateSecurity()">Rotate PIN &amp; AP Pass</button>
        <span id="secMsg" class="mut" style="flex:1;word-break:break-word"></span>
      </div>
      <div class="stat" style="margin-top:12px"><div class="k">System Info</div><div class="v" id="sysInfo" style="font-size:13px">--</div></div>
    </div>

    <div class="card">
      <h3>Updates &amp; Backup (USB `.bin` · huge_app Mode)</h3>
      <div class="row" id="otaRow">
        <input type="file" id="otaFile" accept=".bin" style="flex:1">
        <button class="btn blue" id="otaBtn" onclick="uploadOta()">Flash .bin (USB)</button>
      </div>
      <div id="otaMsg" class="mut" style="margin-bottom:10px">Wi-Fi OTA is disabled under huge_app (3 MB) so full BLE + Wi-Fi run together. Flash .bin via USB at http://127.0.0.1:8080.</div>
      <div class="row" style="margin-bottom:0">
        <button class="btn pill" onclick="downloadBackup()">Download Backup</button>
        <input type="file" id="bakFile" accept=".json" style="flex:1">
        <button class="btn grn" onclick="restoreBackup()">Restore JSON</button>
      </div>
    </div>
  </section>

  <!-- GUIDE -->
  <section id="t-guide">
    <div class="card">
      <h3>Touch Plates (Current Action Mapping)</h3>
      <div class="lap-item"><b>Cheek action</b><span class="mut">Physical Left · GPIO 15 (T3)</span></div>
      <div class="lap-item"><b>Head action</b><span class="mut">Physical Head · GPIO 4 (T0)</span></div>
      <div class="lap-item"><b>Right action</b><span class="mut">Physical Cheek · GPIO 33 (T8)</span></div>
      <div class="lap-item"><b>Left action</b><span class="mut">Physical Right · GPIO 32 (T9)</span></div>
    </div>

    <div class="card">
      <h3>Touch Gestures &amp; Chords</h3>
      <div class="lap-item"><b>Cheek tap</b><span class="mut">Happy cat eyes / Start-Stop timer / Select</span></div>
      <div class="lap-item"><b>Head tap</b><span class="mut">Clock / Lap (4 ms buzz) / Cycle timer preset</span></div>
      <div class="lap-item"><b>Left / Right tap</b><span class="mut">Glance / Switch pages / Menu move</span></div>
      <div class="lap-item"><b>Left hold (0.8s)</b><span class="mut">Back to Cat Eyes / Open Menu</span></div>
      <div class="lap-item"><b>Cheek + Head (2s)</b><span class="mut">Reset Stopwatch or Countdown</span></div>
      <div class="lap-item"><b>Menu Reset Buttons</b><span class="mut">Reset SW &amp; Reset Timer inside OLED Menu</span></div>
      <div class="lap-item"><b>Left + Right (2s)</b><span class="mut">Connect strongest saved Wi-Fi</span></div>
      <div class="lap-item"><b>Left + Right (5s)</b><span class="mut">Force Setup AP (Noby-Setup)</span></div>
    </div>

    <div class="card">
      <h3>How to Connect</h3>
      <div class="lap-item"><b>USB Bridge (No Wi-Fi)</b><span class="mut">http://127.0.0.1:8080</span></div>
      <div class="lap-item"><b>Home Wi-Fi (LAN)</b><span class="mut">http://noby.local</span></div>
      <div class="lap-item"><b>Setup AP (Offline)</b><span class="mut">Noby-Setup / 12345678 · 192.168.4.1</span></div>
      <div class="lap-item"><b>Bluetooth (BLE NUS)</b><span class="mut">ON by default · device name "Noby"</span></div>
      <p class="mut" style="margin:10px 0 0;line-height:1.5">
        <b>Always-On BLE Commands (huge_app 3 MB):</b> Connect with <b>nRF Connect</b>, <b>Serial Bluetooth Terminal</b>, or <b>LightBlue</b> to <b>Noby</b> using Nordic UART Service <code>6E400001-B5A3-F393-E0A9-E50E24DCCA9E</code> (RX <code>6E400002...</code>, TX <code>6E400003...</code>). Send: <code>d 40 80</code>, <code>stop</code>, <code>happy</code>, <code>giggle</code>, <code>love</code>, <code>wink</code>, <code>say Hi!</code>, <code>sw go|lap|rst</code>, <code>cd 0 30 0</code>, <code>cd go|rst</code>, <code>alarm stop</code>, <code>ap</code>, <code>sleep</code>, or JSON <code>{"c":"..."}</code>. Toggle via OLED Menu <b>BT On/Off</b>.
      </p>
    </div>

    <div class="card">
      <h3>Defaults &amp; Behavior</h3>
      <div class="lap-item"><b>Buzzer</b><span class="mut">OFF by default · Lap = 4 ms · Alarms always ring</span></div>
      <div class="lap-item"><b>Sleep Timeout</b><span class="mut">Never (manual Sleep Now / Alarms wake it)</span></div>
      <div class="lap-item"><b>Clock</b><span class="mut">12-hour AM/PM · continuous RTC + NTP drift AI</span></div>
      <div class="lap-item"><b>Speed / Ping Graphs</b><span class="mut">RAM-only (never saved to flash)</span></div>
      <div class="lap-item"><b>OLED Messages</b><span class="mut">Briefly replace eyes (zero overlap)</span></div>
    </div>
  </section>
</main>
<div class="toast" id="toast"></div>

<script>
let ws,cfg=null,wifiList=[],alarms=[],lastLapCount=-1,isLocalUsb=false,joyDragging=false,driveInFlight=false,wsAuthed=false,historyTimer=null;
const CSRF=(document.querySelector('meta[name="noby-csrf"]')||{}).content||'';
const DAYS=['SUN','MON','TUE','WED','THU','FRI','SAT'],MONS=['JAN','FEB','MAR','APR','MAY','JUN','JUL','AUG','SEP','OCT','NOV','DEC'];
const $=id=>document.getElementById(id);
const toast=m=>{const t=$('toast');t.textContent=m;t.style.display='block';clearTimeout(t._h);t._h=setTimeout(()=>t.style.display='none',2200)};
const getPin=()=>{try{return sessionStorage.getItem('nobyPin')||'';}catch(_){return '';}};
const setPin=p=>{try{sessionStorage.setItem('nobyPin',p||'');}catch(_){}};
function authHeaders(extra){
  const h=Object.assign({},extra||{});
  if(isLocalUsb && CSRF) h['X-Noby-Csrf']=CSRF;
  else if(getPin()) h['X-Noby-Pin']=getPin();
  return h;
}
async function apiFetch(url,opts){
  opts=Object.assign({},opts||{});
  opts.headers=authHeaders(opts.headers);
  const r=await fetch(url,opts);
  if(r.status===401 && !isLocalUsb){
    toast('Enter device PIN (shown on OLED AP screen)');
    promptPin();
  }
  return r;
}
async function promptPin(){
  const cur=getPin();
  const p=prompt('Enter 6-digit Noby PIN (OLED Setup AP / USB boot log):',cur);
  if(p===null)return;
  const clean=p.trim();
  if(!/^\d{6}$/.test(clean)){toast('PIN must be 6 digits');return;}
  setPin(clean);
  if(ws && ws.readyState===1) ws.send(JSON.stringify({c:'auth',pin:clean}));
  try{
    const r=await fetch('/api/auth/check',{method:'POST',headers:{'X-Noby-Pin':clean}});
    if(r.ok){toast('PIN accepted');if($('pinBtn'))$('pinBtn').textContent='PIN ✓';}
    else toast(r.status===429?'Too many tries — wait 15s':'Invalid PIN');
  }catch(_){}
}
async function rotateSecurity(){
  if(!confirm('Rotate 6-digit PIN and Setup AP password? You will need the new PIN on Wi-Fi/BLE.')) return;
  try{
    const r=await apiFetch('/api/security/rotate',{method:'POST'});
    if(!r.ok){
      const msg=r.status===404?'Security rotate not supported on this connection':('Security rotate failed ('+r.status+')');
      toast(msg);
      if($('secMsg')) $('secMsg').textContent=msg;
      return;
    }
    let d={};
    try{ d=await r.json(); }catch(_){}
    const pin=d.authPin||'';
    if(pin && !isLocalUsb){
      setPin(pin);
      if(ws && ws.readyState===1) ws.send(JSON.stringify({c:'auth',pin}));
    }
    const ap=d.apPass||d.apPassword||'';
    const parts=[];
    if(pin) parts.push('PIN: '+pin);
    if(ap) parts.push('AP Pass: '+ap);
    if($('secMsg')) $('secMsg').textContent=parts.length?parts.join('  ·  '):'Security rotated';
    toast('Security rotated');
  }catch(_){
    toast('Security rotate failed — check connection');
  }
}
async function downloadBackup(){
  try{
    const r=await apiFetch('/api/backup');
    if(!r.ok){toast('Backup failed');return;}
    const blob=await r.blob();
    const a=document.createElement('a');
    a.href=URL.createObjectURL(blob);
    a.download='noby-backup.json';
    a.click();
    setTimeout(()=>URL.revokeObjectURL(a.href),1000);
    toast('Backup downloaded — Wi-Fi passwords are excluded');
  }catch(_){toast('Backup failed');}
}

document.querySelectorAll('nav button').forEach(b=>{
  b.onclick=()=>{
    document.querySelectorAll('nav button').forEach(x=>x.classList.remove('act'));
    document.querySelectorAll('main section').forEach(x=>x.classList.remove('act'));
    b.classList.add('act'); $('t-'+b.dataset.t).classList.add('act');
    if(b.dataset.t==='net') loadHistory();
  };
});

function fmtSw(ms){
  let s=Math.floor(ms/1000),d=Math.floor((ms%1000)/100),h=Math.floor(s/3600),m=Math.floor((s%3600)/60),ss=s%60;
  return h>0?`${h}:${String(m).padStart(2,'0')}:${String(ss).padStart(2,'0')}`:`${String(m).padStart(2,'0')}:${String(ss).padStart(2,'0')}.${d}`;
}
function fmtCd(ms){
  let s=Math.ceil(ms/1000),h=Math.floor(s/3600),m=Math.floor((s%3600)/60),ss=s%60;
  return `${String(h).padStart(2,'0')}:${String(m).padStart(2,'0')}:${String(ss).padStart(2,'0')}`;
}
function fmtSpd(mbps){
  if(!mbps||mbps<=0.0005)return '--';
  if(mbps<1)return Math.max(1,Math.round(mbps*1000))+'K';
  return Math.round(mbps)+'M';
}

function sendWs(o){
  if(ws && ws.readyState===1 && wsAuthed) ws.send(JSON.stringify(o));
  else apiFetch('/api/cmd',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(o)}).catch(()=>{});
}

function connectWs(){
  isLocalUsb=(location.hostname==='127.0.0.1'||location.hostname==='localhost');
  if(!isLocalUsb && $('otaRow')) $('otaRow').style.display='none';
  if(!isLocalUsb && $('pinBtn')) $('pinBtn').style.display='inline-block';
  if(isLocalUsb && $('lanSpdBtn')) $('lanSpdBtn').style.display='none';
  if(isLocalUsb){
    wsAuthed=true;
    const poll=()=>{
      if(joyDragging) return;
      fetch('/api/status').then(r=>r.json()).then(d=>{$('wsDot').classList.add('ok');applySnap(d);}).catch(()=>$('wsDot').classList.remove('ok'));
    };
    poll(); setInterval(poll,850); if(!historyTimer) historyTimer=setInterval(()=>{if(!joyDragging)loadHistory();},4500); return;
  }
  ws=new WebSocket(`ws://${location.hostname}:81/`);
  ws.onopen=()=>{
    wsAuthed=false;
    $('wsDot').classList.add('ok');
    const pin=getPin();
    if(pin) ws.send(JSON.stringify({c:'auth',pin}));
    else if($('pinBtn')) $('pinBtn').textContent='PIN !';
    loadHistory();
  };
  ws.onclose=()=>{wsAuthed=false;$('wsDot').classList.remove('ok');setTimeout(connectWs,1800);};
  ws.onmessage=e=>{
    try{
      const d=JSON.parse(e.data);
      if(typeof d.auth==='boolean'){
        wsAuthed=d.auth;
        if($('pinBtn')) $('pinBtn').textContent=d.auth?'PIN ✓':'PIN !';
        if(!d.auth) toast('WS auth failed — check PIN');
        return;
      }
      applySnap(d);
    }catch(_){}
  };
  if(!historyTimer) historyTimer=setInterval(()=>{if(!joyDragging)loadHistory();},4500);
}

function applySnap(d){
  const ampm=d.pm?'PM':'AM';
  $('hdrTime').textContent=`${d.h12}:${String(d.min).padStart(2,'0')} ${ampm}`;
  $('hdrCpu').textContent=d.cpu+' MHz';
  if($('hdrBle')) $('hdrBle').textContent=d.bleC?'BLE ●':(d.ble?'BLE':'BLE OFF');
  $('clkHero').innerHTML=`${d.h12}:${String(d.min).padStart(2,'0')}:${String(d.sec).padStart(2,'0')}<small>${ampm}</small>`;
  $('clkDate').textContent=`${DAYS[d.wd%7]} ${String(d.day).padStart(2,'0')} ${MONS[(d.mon-1+12)%12]} ${d.yr}`;
  $('cSrc').textContent=d.ntp?'NTP Synced':'RTC Clock';
  $('cScale').textContent=Number(d.rs).toFixed(6);
  $('cErr').textContent=d.err+' ms';
  $('cSync').textContent=d.sc;
  $('swTime').textContent=fmtSw(d.swMs);
  $('swBtn').textContent=d.swRun?'Stop':'Start';
  $('cdTime').textContent=fmtCd(d.cdMs);
  $('cdBtn').textContent=d.cdRun?'Pause':'Start';
  $('cdState').textContent=d.cdRun?'Running':(d.cdMs===0?'Done':'Ready');
  const tot=d.cdTot||300000;
  $('cdBar').style.width=Math.max(0,Math.min(100,(d.cdMs/tot)*100))+'%';
  if(d.swLaps!==lastLapCount){lastLapCount=d.swLaps;loadLaps();}
  $('nSsid').textContent=d.ssid||'--';
  $('nIp').textContent=d.ip||'--';
  $('nRssi').textContent=d.sta?(d.rssi+' dBm'):(d.ap?'AP CH6':'--');
  $('pLast').textContent=d.pOk?(Math.round(d.pMs)+' ms'):'--';
  $('pAvg').textContent=d.pAvg>0?(Math.round(d.pAvg)+' ms'):'--';
  $('pLoss').textContent=d.pLoss+'%';
  $('spDown').textContent='↓ '+fmtSpd(d.dl);
  $('spUp').textContent='↑ '+fmtSpd(d.ul);
  $('spStat').textContent=d.spSt||'Idle';
  if($('roamStat')) $('roamStat').textContent=`${d.rmToday||0} / ${d.rmMax||0} today`;
  $('driveInfo').textContent=`L ${d.lCmd}% · R ${d.rCmd}%`;
  $('barL').style.width=Math.min(100,Math.abs(d.lCmd))+'%';
  $('barR').style.width=Math.min(100,Math.abs(d.rCmd))+'%';
  $('sysInfo').textContent=`Wake: ${d.wk} · Heap: ${(d.heap/1024).toFixed(0)} KB · Sleep: ${d.slpR>0?d.slpR+'s':'Never'}`;
  const pn=['Cheek (15*)','Head (4)','Right (33*)','Left (32*)'];
  $('plates').innerHTML=d.ta.map((a,i)=>`<div class="plate ${a?'on':''}"><b>${pn[i]}</b><div class="mut">${d.tr[i]} / ${d.tb[i]}</div></div>`).join('');
}

function drawGraph(svgId, seriesList, maxFloor){
  const svg=$(svgId);
  const W=320,H=78,P=6;
  let all=[];
  seriesList.forEach(s=>s.data.forEach(v=>{if(v>=0)all.push(v);}));
  let mx=Math.max(maxFloor,...all,1);
  let out='';
  for(let g=0;g<3;g++){
    const y=P+g*((H-2*P)/2);
    out+=`<line x1="0" y1="${y}" x2="${W}" y2="${y}" stroke="rgba(255,255,255,.06)" stroke-width="1"/>`;
  }
  seriesList.forEach(s=>{
    const d=s.data; if(!d||!d.length)return;
    const step=d.length>1?(W-2*P)/(d.length-1):0;
    let pts=[];
    d.forEach((v,i)=>{
      const x=P+i*step;
      if(v<0){
        out+=`<line x1="${x}" y1="${P}" x2="${x}" y2="${H-P}" stroke="#ff453a" stroke-width="2" opacity="0.7"/>`;
      }else{
        const y=H-P-(v/mx)*(H-2*P);
        pts.push(`${x.toFixed(1)},${y.toFixed(1)}`);
      }
    });
    if(pts.length>1) out+=`<polyline fill="none" stroke="${s.color}" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" points="${pts.join(' ')}"/>`;
    if(pts.length===1){const [x,y]=pts[0].split(',');out+=`<circle cx="${x}" cy="${y}" r="3.5" fill="${s.color}"/>`;}
  });
  svg.innerHTML=out;
}

async function loadHistory(){
  try{
    const h=await (await fetch('/api/history')).json();
    drawGraph('pingSvg',[{data:h.ping||[],color:'#0a84ff'}],20);
    drawGraph('spdSvg',[{data:h.dl||[],color:'#5ac8fa'},{data:h.ul||[],color:'#30d158'}],2);
  }catch(_){}
}

async function loadCfg(){
  try{
    const r=await apiFetch('/api/config');
    if(!r.ok){toast('Failed to load settings ('+r.status+')');return;}
    cfg=await r.json();
    $('robName').value=cfg.robotName||'Noby';
    $('apSsid').value=cfg.apSsid||'Noby-Setup';
    $('ntpSrv').value=cfg.ntpServer||'pool.ntp.org';
    $('tzOff').value=String(cfg.tzOffsetSec??19800);
    $('sleepSec').value=cfg.sleepTimeoutSec;
    $('contrast').value=cfg.oledContrast; $('cVal').textContent=cfg.oledContrast;
    $('touchSens').value=cfg.touchSensPct; $('tVal').textContent=cfg.touchSensPct;
    $('maxSpd').value=cfg.maxSpeedPct; $('mVal').textContent=cfg.maxSpeedPct;
    $('buzOn').checked=!!cfg.buzzerEnabled;
    $('bleOn').checked=cfg.bleEnabled!==false;
    $('pinkTouch').checked=cfg.pinkLedOnTouch!==false;
    $('bootEyes').checked=!!cfg.bootToEyes;
    $('invMot').checked=!!cfg.invertMotors;
    $('autoRoam').checked=cfg.autoRoamEnabled!==false;
    $('roamMove').checked=!!cfg.roamMoveEnabled;
    $('roamBuz').checked=!!cfg.roamBuzzerEnabled;
    $('happyWig').checked=cfg.happyWiggleEnabled!==false;
    $('roamInt').value=String(cfg.roamIntervalMin||1);
    $('roamMax').value=cfg.roamMaxMovesDay!=null?cfg.roamMaxMovesDay:24;
  }catch(_){toast('Failed to load settings');}
}

async function loadWifi(){
  try{
    const r=await apiFetch('/api/wifi');
    if(!r.ok){toast('Failed to load Wi-Fi ('+r.status+')');return;}
    wifiList=await r.json();
    if(!wifiList.length) wifiList=[{ssid:'',pass:''}];
    renderWifi();
  }catch(_){toast('Failed to load Wi-Fi');}
}
function renderWifi(){
  const root=$('wifiList');
  root.replaceChildren();
  wifiList.forEach((w,i)=>{
    const row=document.createElement('div'); row.className='wifi-row';
    const inpS=document.createElement('input');
    inpS.value=w.ssid||''; inpS.placeholder='Wi-Fi SSID';
    inpS.addEventListener('input',()=>{wifiList[i].ssid=inpS.value;});
    const inpP=document.createElement('input');
    inpP.type='password'; inpP.value=w.pass||''; inpP.placeholder='Password';
    inpP.addEventListener('input',()=>{wifiList[i].pass=inpP.value;});
    const del=document.createElement('button');
    del.className='btn red'; del.style.padding='7px 10px'; del.textContent='✕';
    del.addEventListener('click',()=>{wifiList.splice(i,1);renderWifi();});
    row.append(inpS,inpP,del);
    root.appendChild(row);
  });
}
function addWifiRow(){if(wifiList.length>=16)return toast('Max 16 networks');wifiList.push({ssid:'',pass:''});renderWifi();}
async function saveWifi(){
  try{
    const clean=wifiList.filter(w=>w.ssid&&w.ssid.trim());
    const r=await apiFetch('/api/wifi',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(clean)});
    if(r.ok){toast('Saved '+clean.length+' network(s)');await loadWifi();}
    else toast('Failed to save Wi-Fi ('+r.status+')');
  }catch(_){toast('Failed to save Wi-Fi');}
}

async function patchCfg(obj,msg){
  try{
    const r=await apiFetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(obj)});
    if(r.ok){toast(msg||'Saved');await loadCfg();return true;}
    toast('Save failed ('+r.status+')');
    return false;
  }catch(_){toast('Save failed');return false;}
}
async function saveClockCfg(){
  const ok=await patchCfg({ntpServer:$('ntpSrv').value.trim(),tzOffsetSec:Number($('tzOff').value)},'Clock saved');
  if(ok) sendWs({c:'ntp'});
}
async function saveSys(){
  const obj={
    robotName:$('robName').value.trim()||'Noby',
    apSsid:$('apSsid').value.trim()||'Noby-Setup',
    sleepTimeoutSec:Number($('sleepSec').value),
    oledContrast:Number($('contrast').value),
    touchSensPct:Number($('touchSens').value),
    maxSpeedPct:Number($('maxSpd').value),
    buzzerEnabled:$('buzOn').checked,
    bleEnabled:$('bleOn').checked,
    pinkLedOnTouch:$('pinkTouch').checked,
    bootToEyes:$('bootEyes').checked,
    invertMotors:$('invMot').checked,
    autoRoamEnabled:$('autoRoam').checked,
    roamMoveEnabled:$('roamMove').checked,
    roamBuzzerEnabled:$('roamBuz').checked,
    happyWiggleEnabled:$('happyWig').checked,
    roamIntervalMin:Number($('roamInt').value),
    roamMaxMovesDay:Number($('roamMax').value)
  };
  const apPass=$('apPass')?$('apPass').value:'';
  if(apPass.length>=8) obj.apPass=apPass;
  const ok=await patchCfg(obj,'All settings saved');
  if(ok && $('apPass')) $('apPass').value='';
}
async function restoreBackup(){
  const f=$('bakFile').files[0]; if(!f)return toast('Pick a backup .json');
  const txt=await f.text();
  const r=await apiFetch('/api/restore',{method:'POST',headers:{'Content-Type':'application/json'},body:txt});
  if(r.ok){toast('Backup restored — existing Wi-Fi passwords kept');await loadCfg();await loadAlarms();await loadWifi();}
  else toast('Restore failed');
}
['contrast','touchSens','maxSpd'].forEach((id,k)=>{
  const tgt=['cVal','tVal','mVal'][k];
  $(id).oninput=()=>$(tgt).textContent=$(id).value;
});

async function scanWifi(){
  const box=$('scanRes');
  box.replaceChildren();
  const st=document.createElement('span'); st.className='mut'; st.textContent='Scanning...';
  box.appendChild(st);
  const r=await apiFetch('/api/wifi/scan');
  if(!r.ok){st.textContent='Scan failed';return;}
  const list=await r.json();
  box.replaceChildren();
  list.forEach(n=>{
    const b=document.createElement('button');
    b.className='btn pill'; b.style.margin='2px'; b.style.fontSize='12px';
    const name=document.createTextNode((n.ssid||'')+' ');
    const rssi=document.createElement('span'); rssi.className='mut'; rssi.textContent=String(n.rssi);
    b.append(name,rssi);
    b.addEventListener('click',()=>pickSsid(n.ssid||''));
    box.appendChild(b);
  });
}
function pickSsid(s){
  let ex=wifiList.find(w=>w.ssid===s);
  if(!ex){wifiList.push({ssid:s,pass:''});renderWifi();}
  toast('Added '+s+' — enter password & Save');
}

async function loadAlarms(){
  try{
    const res=await apiFetch('/api/alarms');
    if(!res.ok){toast('Failed to load alarms ('+res.status+')');return;}
    alarms=await res.json();
    const root=$('alarmList');
    root.replaceChildren();
    const DAY_LETTERS=['S','M','T','W','T','F','S'];
    alarms.forEach((a,i)=>{
      let h12=a.hour24%12; if(h12===0)h12=12; const pm=a.hour24>=12;
      const row=document.createElement('div'); row.className='alarm-row';
      const sw=document.createElement('label'); sw.className='sw';
      const en=document.createElement('input'); en.type='checkbox'; en.id='ae'+i; en.checked=!!a.enabled;
      const tk=document.createElement('span'); tk.className='tk';
      sw.append(en,tk);
      const hi=document.createElement('input'); hi.id='ah'+i; hi.type='number'; hi.min='1'; hi.max='12'; hi.value=String(h12); hi.style.width='54px';
      const colon=document.createElement('span'); colon.textContent=':';
      const mi=document.createElement('input'); mi.id='am'+i; mi.type='number'; mi.min='0'; mi.max='59'; mi.value=String(a.minute).padStart(2,'0'); mi.style.width='54px';
      const ap=document.createElement('select'); ap.id='ap'+i;
      [['0','AM'],['1','PM']].forEach(([v,t])=>{const o=document.createElement('option');o.value=v;o.textContent=t;ap.appendChild(o);});
      ap.value=pm?'1':'0';
      const li=document.createElement('input'); li.id='al'+i; li.value=a.label||('Alarm '+(i+1)); li.style.flex='1'; li.style.minWidth='90px';
      const ds=document.createElement('select'); ds.id='ad'+i;
      [['127','Daily'],['0','Once'],['62','Wkdays']].forEach(([v,t])=>{const o=document.createElement('option');o.value=v;o.textContent=t;ds.appendChild(o);});
      let mask=(a.daysMask!=null&&!isNaN(Number(a.daysMask)))?Number(a.daysMask):127;
      const dayPills=document.createElement('div');
      dayPills.style.display='flex'; dayPills.style.flexWrap='wrap'; dayPills.style.gap='4px'; dayPills.style.width='100%';
      const pillBtns=[];
      const ensureCustom=()=>{
        let cust=Array.from(ds.options).find(o=>['127','0','62'].indexOf(o.value)<0);
        if(!cust){cust=document.createElement('option');cust.value=String(mask);cust.textContent='Custom';ds.appendChild(cust);}
        return cust;
      };
      const syncSelect=()=>{
        const val=String(mask);
        if(['127','0','62'].indexOf(val)>=0){ds.value=val;}
        else{const cust=ensureCustom();cust.value=val;cust.textContent='Custom';ds.value=val;}
      };
      const syncPills=()=>{pillBtns.forEach((b,bit)=>b.classList.toggle('blue',!!(mask&(1<<bit))));};
      DAY_LETTERS.forEach((letter,bit)=>{
        const b=document.createElement('button');
        b.type='button'; b.className='btn pill'; b.textContent=letter;
        b.style.padding='5px 9px'; b.style.fontSize='12px'; b.style.minWidth='0';
        b.addEventListener('click',()=>{mask=mask^(1<<bit);syncPills();syncSelect();});
        pillBtns.push(b); dayPills.appendChild(b);
      });
      ds.addEventListener('change',()=>{mask=Number(ds.value)||0;syncPills();});
      syncPills(); syncSelect();
      row.append(sw,hi,colon,mi,ap,li,ds,dayPills);
      root.appendChild(row);
    });
  }catch(_){toast('Failed to load alarms');}
}
async function saveAlarms(){
  try{
    const out=[0,1,2,3].map(i=>{
      let h=Math.max(1,Math.min(12,Number($('ah'+i).value)||12));
      const pm=$('ap'+i).value==='1';
      let h24=(h%12)+(pm?12:0);
      return {enabled:$('ae'+i).checked,hour24:h24,minute:Math.max(0,Math.min(59,Number($('am'+i).value)||0)),daysMask:Number($('ad'+i).value),label:$('al'+i).value.trim()||('Alarm '+(i+1))};
    });
    const r=await apiFetch('/api/alarms',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(out)});
    if(r.ok) toast('Alarms saved');
    else toast('Failed to save alarms ('+r.status+')');
  }catch(_){toast('Failed to save alarms');}
}

async function loadLaps(){
  try{
    const r=await apiFetch('/api/laps');
    if(!r.ok){toast('Failed to load laps ('+r.status+')');return;}
    const laps=await r.json();
    $('lapList').innerHTML=laps.map(l=>`<div class="lap-item"><b>Lap ${l.n}</b><span>+${fmtSw(l.lap)}</span><span class="mut">${fmtSw(l.split)}</span></div>`).join('')||'<div class="mut" style="text-align:center;padding:10px">No laps recorded yet</div>';
  }catch(_){toast('Failed to load laps');}
}

function pickPreset(mins){
  document.querySelectorAll('.btn.preset').forEach(b=>b.classList.toggle('act',Number(b.dataset.m)===mins));
  const h=Math.floor(mins/60),m=mins%60;
  $('cdH').value=h;$('cdM').value=m;$('cdS').value=0;
  sendWs({c:'cd_set',h,m,s:0});
  toast(mins>=60?'Timer set: 1 hour':`Timer set: ${mins} min`);
}
function setCd(){
  document.querySelectorAll('.btn.preset').forEach(b=>b.classList.remove('act'));
  sendWs({c:'cd_set',h:Number($('cdH').value)||0,m:Number($('cdM').value)||0,s:Number($('cdS').value)||0});
  toast('Custom timer set');
}

async function runLanSpeed(){
  if(isLocalUsb){toast('Open over Wi-Fi for LAN speed test');return;}
  $('spStat').textContent='Testing ↓';
  const t0=performance.now();
  const res=await fetch('/api/speed/down?kb=512',{cache:'no-store'});
  const buf=await res.arrayBuffer();
  const dl=(buf.byteLength*8)/(((performance.now()-t0)/1000)*1e6);
  $('spDown').textContent='↓ '+fmtSpd(dl);
  $('spStat').textContent='Testing ↑';
  const fd=new FormData();
  fd.append('f',new Blob([new Uint8Array(256*1024)]),'t.bin');
  const t1=performance.now();
  await apiFetch('/api/speed/up',{method:'POST',body:fd});
  const ul=(256*1024*8)/(((performance.now()-t1)/1000)*1e6);
  $('spUp').textContent='↑ '+fmtSpd(ul);
  $('spStat').textContent='LAN Done';
  await apiFetch(`/api/speed/report?dl=${dl.toFixed(2)}&ul=${ul.toFixed(2)}`,{method:'POST'});
  loadHistory();
  toast(`↓ ${fmtSpd(dl)}  ↑ ${fmtSpd(ul)}`);
}

function uploadOta(){
  if(!isLocalUsb){toast('Flash .bin only via USB proxy (127.0.0.1:8080)');return;}
  const f=$('otaFile').files[0]; if(!f)return toast('Select a .bin file');
  const fd=new FormData(); fd.append('update',f);
  $('otaMsg').textContent='Uploading...';
  apiFetch('/api/ota',{method:'POST',body:fd}).then(r=>r.text()).then(t=>{$('otaMsg').textContent=t;toast(t);});
}

(()=>{
  const joy=$('joy'),knob=$('knob'),R=73;
  let lastSend=0,pending=null,lastX=0,lastY=0,keepTimer=null,trailTimer=null,activePtrId=null;
  function pushDrive(x,y){
    if(ws && ws.readyState===1 && wsAuthed){ws.send(JSON.stringify({c:'drive',x,y}));return;}
    if(driveInFlight){pending={x,y};return;}
    driveInFlight=true;
    apiFetch('/api/cmd',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({c:'drive',x,y})})
      .catch(()=>{})
      .finally(()=>{driveInFlight=false;if(pending&&joyDragging){const p=pending;pending=null;pushDrive(p.x,p.y);}});
  }
  function flushLatest(){
    if(!joyDragging)return;
    lastSend=Date.now();
    if(trailTimer){clearTimeout(trailTimer);trailTimer=null;}
    pushDrive(lastX,lastY);
  }
  function upd(cx,cy,force){
    const rc=joy.getBoundingClientRect();
    let dx=cx-(rc.left+rc.width/2),dy=cy-(rc.top+rc.height/2);
    const len=Math.hypot(dx,dy);
    if(len>R){dx=dx/len*R;dy=dy/len*R;}
    knob.style.left=(R+dx)+'px'; knob.style.top=(R+dy)+'px';
    lastX=Math.round((dx/R)*100); lastY=Math.round((-dy/R)*100);
    const minGap=isLocalUsb?80:60;
    const elapsed=Date.now()-lastSend;
    if(force||elapsed>=minGap){
      flushLatest();
    }else if(!trailTimer){
      trailTimer=setTimeout(flushLatest,minGap-elapsed);
    }
  }
  function end(){
    if(!joyDragging)return;
    joyDragging=false; pending=null; activePtrId=null;
    if(keepTimer){clearInterval(keepTimer);keepTimer=null;}
    if(trailTimer){clearTimeout(trailTimer);trailTimer=null;}
    lastX=0; lastY=0;
    knob.style.left=R+'px'; knob.style.top=R+'px';
    sendWs({c:'stop'});
  }
  joy.addEventListener('pointerdown',e=>{
    if(joyDragging)return;
    joyDragging=true; activePtrId=e.pointerId;
    try{joy.setPointerCapture(e.pointerId);}catch(_){}
    upd(e.clientX,e.clientY,true);
    if(keepTimer)clearInterval(keepTimer);
    keepTimer=setInterval(()=>{if(joyDragging)flushLatest();},100);
  });
  joy.addEventListener('pointermove',e=>{if(joyDragging&&e.pointerId===activePtrId)upd(e.clientX,e.clientY,false);});
  joy.addEventListener('pointerup',e=>{if(e.pointerId===activePtrId)end();});
  joy.addEventListener('pointercancel',e=>{if(e.pointerId===activePtrId)end();});
  joy.addEventListener('lostpointercapture',end);
  window.addEventListener('blur',end);
  document.addEventListener('visibilitychange',()=>{if(document.hidden)end();});
})();

loadCfg(); loadWifi(); loadAlarms(); loadLaps(); connectWs();
</script>
</body>
</html>
)rawliteral";
