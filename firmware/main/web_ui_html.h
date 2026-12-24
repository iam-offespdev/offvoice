#pragma once

static const char WEB_UI_HTML[] = R"rawliteral(<!DOCTYPE html>
<html lang="en" data-theme="green">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>OffVoice — ESP32-S3</title>
<style>
:root,[data-theme="green"]{--bg:#050806;--sb:#070c09;--s1:#0b120e;--s2:#0f1813;--s3:#14201a;--con:#040705;--g1:rgba(52,245,134,.08);--g2:rgba(16,185,129,.06);--bd:rgba(52,245,134,.14);--bds:rgba(52,245,134,.08);--bdh:rgba(52,245,134,.44);--tx:#ebfff3;--tx2:#a8ccb7;--mu:#5f826e;--ac:#34f586;--acs:rgba(52,245,134,.10);--acg:rgba(52,245,134,.24);--bt:#04120a;--ok:#34f586;--wn:#f5b942;--dg:#ff5f6d;--bi:rgba(52,245,134,.14);--bl:#179c56;--bm:#34f586;--bh:#f5b942}
[data-theme="amber"]{--bg:#090603;--sb:#0c0805;--s1:#120d08;--s2:#18110b;--s3:#21170e;--con:#060402;--g1:rgba(255,174,36,.09);--g2:rgba(245,120,24,.06);--bd:rgba(255,174,36,.15);--bds:rgba(255,174,36,.08);--bdh:rgba(255,174,36,.46);--tx:#fff5e3;--tx2:#d4b98d;--mu:#8a704a;--ac:#ffae24;--acs:rgba(255,174,36,.11);--acg:rgba(255,174,36,.24);--bt:#160c02;--ok:#6de086;--wn:#ffae24;--dg:#ff6259;--bi:rgba(255,174,36,.14);--bl:#b36b14;--bm:#ffae24;--bh:#ffe184}
[data-theme="ice"]{--bg:#04070b;--sb:#060a10;--s1:#0a1017;--s2:#0e1721;--s3:#131f2c;--con:#03060a;--g1:rgba(56,224,255,.09);--g2:rgba(56,152,255,.06);--bd:rgba(56,224,255,.15);--bds:rgba(56,224,255,.08);--bdh:rgba(56,224,255,.46);--tx:#eafaff;--tx2:#a6cbd9;--mu:#5c7e8f;--ac:#38e0ff;--acs:rgba(56,224,255,.11);--acg:rgba(56,224,255,.24);--bt:#031017;--ok:#38f0a4;--wn:#f5b942;--dg:#ff5f6d;--bi:rgba(56,224,255,.14);--bl:#178eb8;--bm:#38e0ff;--bh:#f5b942}
*{box-sizing:border-box}html,body{margin:0;padding:0;min-height:100vh}
body{font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--bg);color:var(--tx);-webkit-font-smoothing:antialiased;transition:background .2s,color .2s}
.amb{position:fixed;inset:0;pointer-events:none;z-index:0;background:radial-gradient(820px circle at 84% -8%,var(--g1),transparent 58%),radial-gradient(620px circle at 10% 90%,var(--g2),transparent 56%)}
.mono{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-variant-numeric:tabular-nums}
.shell{position:relative;z-index:1;display:grid;grid-template-columns:244px minmax(0,1fr);min-height:100vh}
.sb{position:sticky;top:0;height:100vh;display:flex;flex-direction:column;padding:18px 14px;background:var(--sb);border-right:1px solid var(--bd);overflow-y:auto}
.brand{display:flex;align-items:center;gap:11px;padding:2px 6px 20px}
.mark{width:36px;height:36px;border-radius:10px;display:grid;place-items:center;background:var(--acs);border:1px solid var(--bdh);color:var(--ac);box-shadow:0 0 16px var(--acs);flex-shrink:0}
.btitle{font-size:15px;font-weight:700;letter-spacing:-.02em;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.bsub{font-size:10px;color:var(--mu);margin-top:2px}
.lbl{font-size:9.5px;font-weight:700;letter-spacing:.12em;color:var(--mu);padding:0 8px 8px}
.nav{display:flex;flex-direction:column;gap:4px}
.tab{display:flex;align-items:center;gap:10px;width:100%;padding:9px 11px;border-radius:9px;background:transparent;border:1px solid transparent;color:var(--tx2);font:500 13px inherit;text-align:left;cursor:pointer;transition:.14s}
.tab svg{color:var(--mu);flex-shrink:0}.tab .idx{margin-left:auto;font-size:9.5px;color:var(--mu);opacity:.7}
.tab:hover{background:var(--s1);color:var(--tx)}.tab.active{background:var(--acs);border-color:var(--bdh);color:var(--ac);font-weight:600}.tab.active svg,.tab.active .idx{color:var(--ac);opacity:1}
.sbf{margin-top:auto;padding-top:16px;display:flex;flex-direction:column;gap:11px}
.spec{background:var(--s1);border:1px solid var(--bd);border-radius:11px;padding:11px}
.spec-h{display:flex;justify-content:space-between;font-size:9.5px;font-weight:700;letter-spacing:.1em;color:var(--mu);margin-bottom:9px}
.spec-b{color:var(--ac);background:var(--acs);padding:2px 6px;border-radius:5px;font-size:8.5px}
.spec-g{display:grid;grid-template-columns:1fr 1fr;gap:7px}.spec-g>div{display:flex;flex-direction:column;gap:1px}
.sk{font-size:8.5px;color:var(--mu)}.sv{font-size:10.5px;color:var(--tx);font-weight:600}
.th-box{display:grid;grid-template-columns:repeat(3,1fr);gap:4px;padding:4px;border-radius:9px;background:var(--con);border:1px solid var(--bd)}
.th-btn{display:inline-flex;align-items:center;justify-content:center;gap:4px;border:1px solid transparent;background:transparent;color:var(--mu);padding:5px 3px;border-radius:6px;font:600 9.5px ui-monospace,monospace;cursor:pointer}
.th-btn.active{background:var(--acs);border-color:var(--bdh);color:var(--ac)}
.sw{width:7px;height:7px;border-radius:50%}.sw-g{background:#34f586;box-shadow:0 0 6px #34f586}.sw-a{background:#ffae24;box-shadow:0 0 6px #ffae24}.sw-i{background:#38e0ff;box-shadow:0 0 6px #38e0ff}
.ws{display:flex;flex-direction:column;min-width:0}
.hdr{position:sticky;top:0;z-index:20;display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:10px;padding:14px 24px;background:color-mix(in srgb,var(--bg) 84%,transparent);border-bottom:1px solid var(--bd);backdrop-filter:blur(12px)}
.hdr h1{margin:0;font-size:18px;font-weight:700;letter-spacing:-.02em}.hdr p{margin:2px 0 0;font-size:12px;color:var(--mu)}
.row{display:flex;flex-wrap:wrap;gap:8px;align-items:center}.rb{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:10px}
.pill{display:inline-flex;align-items:center;gap:6px;padding:5px 11px;border-radius:999px;font-size:11px;font-weight:600;background:var(--s1);border:1px solid var(--bd);color:var(--tx2)}
.pill::before{content:"";width:6px;height:6px;border-radius:50%;background:var(--mu)}
.pill.on{color:var(--ok);border-color:color-mix(in srgb,var(--ok) 42%,transparent);background:color-mix(in srgb,var(--ok) 9%,transparent)}.pill.on::before{background:var(--ok);box-shadow:0 0 8px var(--ok)}
.pill.listen{color:var(--ac);border-color:var(--bdh);background:var(--acs);animation:pl 1.1s infinite}.pill.listen::before{background:var(--ac);box-shadow:0 0 9px var(--ac)}
@keyframes pl{0%,100%{opacity:1}50%{opacity:.55}}
.body{padding:20px 24px 40px;max-width:1200px;width:100%}
.stats{display:grid;grid-template-columns:repeat(6,minmax(0,1fr));gap:9px;margin-bottom:13px}
@media(max-width:1100px){.stats{grid-template-columns:repeat(3,minmax(0,1fr))}}
@media(max-width:600px){.stats{grid-template-columns:repeat(2,minmax(0,1fr))}}
.stat{background:var(--s1);border:1px solid var(--bd);border-radius:11px;padding:11px 13px}
.stat .k{font-size:9px;text-transform:uppercase;letter-spacing:.09em;color:var(--mu)}
.stat .v{font-size:14px;font-weight:700;margin-top:5px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;color:var(--tx)}
.meter{height:4px;background:var(--con);border-radius:99px;overflow:hidden;margin-top:7px}.meter>div{height:100%;width:0;background:var(--ac);box-shadow:0 0 8px var(--acg);transition:width .14s}
.card{background:var(--s1);border:1px solid var(--bd);border-radius:13px;padding:16px 18px;box-shadow:inset 0 1px 0 rgba(255,255,255,.03),0 10px 28px rgba(0,0,0,.38)}
.clbl{font-size:10px;font-weight:700;letter-spacing:.1em;color:var(--tx)}.csub{font-size:12px;color:var(--mu);margin-top:2px}
.chip{font-size:10.5px;font-weight:600;color:var(--tx2);background:var(--con);border:1px solid var(--bd);padding:4px 9px;border-radius:7px}.chip.hi{color:var(--ac);border-color:var(--bdh)}
canvas{width:100%;height:106px;display:block;border-radius:10px;background:var(--con);border:1px solid var(--bd);margin-top:10px}
.diag{margin-top:10px;padding:10px 12px;border-radius:9px;background:var(--con);border:1px solid var(--bd);font-size:12.5px;display:none}
.err{display:none;margin-bottom:10px;padding:9px 12px;border-radius:9px;border:1px solid color-mix(in srgb,var(--dg) 45%,transparent);background:color-mix(in srgb,var(--dg) 11%,transparent);color:var(--dg);font-size:11.5px}
.panel{display:none}.panel.active{display:block;animation:fi .16s ease}@keyframes fi{from{opacity:0;transform:translateY(3px)}to{opacity:1;transform:none}}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:6px;border:1px solid var(--bd);background:var(--s2);color:var(--tx);padding:8px 13px;border-radius:8px;font:600 12.5px inherit;cursor:pointer;transition:.14s;white-space:nowrap}
.btn:hover{border-color:var(--bdh);color:var(--ac)}
.btn.pri{background:var(--ac);border-color:var(--ac);color:var(--bt);box-shadow:0 0 18px var(--acs)}.btn.pri:hover{filter:brightness(1.07);color:var(--bt)}
.btn.ok{background:color-mix(in srgb,var(--ok) 13%,transparent);border-color:color-mix(in srgb,var(--ok) 44%,transparent);color:var(--ok)}
.btn.dng{background:color-mix(in srgb,var(--dg) 11%,transparent);border-color:color-mix(in srgb,var(--dg) 42%,transparent);color:var(--dg)}
.btn.gh{background:var(--con);color:var(--tx2)}
.btn.on{background:var(--acs);border-color:var(--bdh);color:var(--ac)}.btn.off{background:var(--con);border-color:var(--bd);color:var(--mu)}
.btn.sm{padding:5px 10px;font-size:11.5px;border-radius:7px}
.cmd-h{display:grid;grid-template-columns:36px minmax(140px,1.35fr) minmax(125px,.95fr) minmax(200px,1.5fr) auto;gap:10px;padding:0 10px 7px;margin:12px 0 7px;border-bottom:1px solid var(--bds);font-size:9px;font-weight:700;letter-spacing:.1em;color:var(--mu)}
.cmd-h .ar{text-align:right;min-width:138px}
.cmds{display:flex;flex-direction:column;gap:6px}
.cmd{display:grid;grid-template-columns:36px minmax(140px,1.35fr) minmax(125px,.95fr) minmax(200px,1.5fr) auto;gap:10px;align-items:center;background:var(--s2);border:1px solid var(--bds);border-radius:9px;padding:9px 10px;transition:.14s}
.cmd>div{min-width:0}.cmd:hover{border-color:var(--bdh)}.cmd.dis{opacity:.55}
.cnum{font-size:10.5px;font-weight:600;color:var(--mu);text-align:center;padding:4px 0;border-radius:6px;background:var(--con);border:1px solid var(--bds)}
.cact{display:flex;gap:5px;justify-content:flex-end;min-width:138px}
.mini{display:grid;grid-template-columns:repeat(auto-fit,minmax(62px,1fr));gap:6px;align-items:end}
.pf{display:flex;flex-direction:column;gap:2px;min-width:0}.pf span{font:600 8.5px ui-monospace,monospace;letter-spacing:.06em;color:var(--mu);text-transform:uppercase}
input,select{width:100%;background:var(--con);border:1px solid var(--bd);color:var(--tx);padding:7px 9px;border-radius:7px;font:12px ui-monospace,SFMono-Regular,Menlo,monospace;outline:none;transition:.14s}
input:focus,select:focus{border-color:var(--ac);box-shadow:0 0 0 3px var(--acs)}
input[type=color]{padding:2px;height:32px;cursor:pointer}
label{display:block;font:600 9.5px ui-monospace,monospace;text-transform:uppercase;letter-spacing:.06em;color:var(--mu);margin-bottom:4px}
.g2{display:grid;grid-template-columns:repeat(auto-fit,minmax(290px,1fr));gap:14px}
.fg{display:grid;grid-template-columns:repeat(auto-fit,minmax(135px,1fr));gap:10px}
.gt{font-size:9px;font-weight:700;letter-spacing:.11em;color:var(--ac);margin:14px 0 8px}.gt:first-of-type{margin-top:2px}
.evs{display:flex;flex-direction:column;gap:6px;max-height:420px;overflow:auto;margin-top:12px}
.ev{display:flex;justify-content:space-between;align-items:center;gap:10px;background:var(--s2);border:1px solid var(--bds);border-radius:8px;padding:8px 11px;font-size:12.5px}
.ev .k{font:700 9.5px ui-monospace,monospace;text-transform:uppercase;padding:2px 7px;border-radius:5px;background:var(--con);margin-right:8px}
.ev.wake .k{color:var(--ac)}.ev.command .k{color:var(--ok)}.ev.timeout .k,.ev.low_conf .k{color:var(--wn)}.ev.reload .k{color:var(--tx2)}
.hint{color:var(--mu);font-size:12px;margin-top:8px}
.toast{position:fixed;bottom:18px;right:18px;background:var(--s3);border:1px solid var(--bdh);color:var(--tx);padding:10px 15px;border-radius:9px;font-size:12.5px;font-weight:500;display:none;z-index:99;box-shadow:0 10px 28px rgba(0,0,0,.5)}
@media(max-width:860px){.shell{grid-template-columns:1fr}.sb{position:static;height:auto;border-right:none;border-bottom:1px solid var(--bd);padding:12px 14px;gap:10px}.brand{padding:0}.lbl,.spec{display:none}.nav{flex-direction:row;overflow-x:auto}.tab{width:auto;white-space:nowrap}.tab .idx{display:none}.sbf{padding-top:0}.hdr,.body{padding-left:14px;padding-right:14px}.cmd-h,.cnum{display:none}.cmd{grid-template-columns:1fr}.cact{justify-content:flex-start;min-width:0}}
</style>
</head>
<body>
<div class="amb"></div>
<div class="shell">
  <aside class="sb">
    <div class="brand">
      <div class="mark"><svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M12 2a3 3 0 0 0-3 3v7a3 3 0 0 0 6 0V5a3 3 0 0 0-3-3Z"/><path d="M19 10v2a7 7 0 0 1-14 0v-2"/><line x1="12" x2="12" y1="19" y2="22"/></svg></div>
      <div style="min-width:0"><div class="btitle" id="devTitle">OffVoice S3</div><div class="bsub mono">WIFI CONSOLE &middot; OFFLINE</div></div>
    </div>
    <div class="lbl mono">WORKSPACE</div>
    <nav class="nav">
      <button class="tab active" onclick="showTab('cmds',this,'Voice Commands','Custom offline commands compiled on-device via flite_g2p & MultiNet7')"><svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M2 10v3"/><path d="M6 6v11"/><path d="M10 3v18"/><path d="M14 8v7"/><path d="M18 5v13"/><path d="M22 10v3"/></svg><span>Commands</span><span class="idx mono">01</span></button>
      <button class="tab" onclick="showTab('hw',this,'Audio &amp; Detection','Tune I2S microphone pins, gain, timeout and confidence threshold')"><svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.26.6.77 1.02 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1Z"/></svg><span>Audio &amp; SR</span><span class="idx mono">02</span></button>
      <button class="tab" onclick="showTab('wifi',this,'Wi-Fi Network','Configure SoftAP hotspot and home router credentials')"><svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M12 20h.01"/><path d="M2 8.82a15 15 0 0 1 20 0"/><path d="M5 12.86a10 10 0 0 1 14 0"/><path d="M8.5 16.43a5 5 0 0 1 7 0"/></svg><span>Wi-Fi</span><span class="idx mono">03</span></button>
      <button class="tab" onclick="showTab('nodes',this,'ESP-NOW Nodes','Manage wireless remote ESP nodes, online status &amp; custom .ino code');loadNodes()"><svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><rect x="2" y="14" width="6" height="6" rx="1"/><rect x="16" y="14" width="6" height="6" rx="1"/><rect x="9" y="4" width="6" height="6" rx="1"/><path d="M12 10v4"/><path d="M5 14v-2a2 2 0 0 1 2-2h10a2 2 0 0 1 2 2v2"/></svg><span>ESP-NOW</span><span class="idx mono">04</span></button>
      <button class="tab" onclick="showTab('logs',this,'Live Events','Real-time wake word, command detection and confidence history')"><svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><polyline points="4 17 10 11 4 5"/><line x1="12" x2="20" y1="19" y2="19"/></svg><span>Live Events</span><span class="idx mono">05</span></button>
      <button class="tab" onclick="showTab('led',this,'WLED &amp; Music Sync','Customizable WS2812 strip, 17 effects and real-time audio reactive sync');loadLed()"><svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M9 18h6"/><path d="M10 22h4"/><path d="M12 2a7 7 0 0 0-4 12.7c.7.6 1 1.4 1 2.3h6c0-.9.3-1.7 1-2.3A7 7 0 0 0 12 2Z"/></svg><span>LED &amp; Music</span><span class="idx mono">06</span></button>
    </nav>
    <div class="sbf">
      <div class="spec">
        <div class="spec-h mono"><span>RUNTIME</span><span class="spec-b">OFFLINE</span></div>
        <div class="spec-g mono">
          <div><span class="sk">ENGINE</span><span class="sv">ESP-SR v2</span></div>
          <div><span class="sk">WAKE</span><span class="sv">wn9_alexa</span></div>
          <div><span class="sk">MODEL</span><span class="sv">mn7_en</span></div>
          <div><span class="sk">TARGET</span><span class="sv">ESP32-S3</span></div>
        </div>
      </div>
      <div>
        <div class="lbl mono" style="padding:0 3px 5px">PHOSPHOR</div>
        <div class="th-box">
          <button class="th-btn active" data-th="green" onclick="setTheme('green')"><span class="sw sw-g"></span>GRN</button>
          <button class="th-btn" data-th="amber" onclick="setTheme('amber')"><span class="sw sw-a"></span>AMB</button>
          <button class="th-btn" data-th="ice" onclick="setTheme('ice')"><span class="sw sw-i"></span>ICE</button>
        </div>
      </div>
    </div>
  </aside>

  <div class="ws">
    <header class="hdr">
      <div><h1 id="wsT">Voice Commands</h1><p id="wsD">Custom offline commands compiled on-device via flite_g2p &amp; MultiNet7</p></div>
      <div class="row">
        <span id="stateBadge" class="pill mono">Connecting...</span>
        <button class="btn pri" onclick="saveConfig()">Save &amp; Apply Live</button>
      </div>
    </header>

    <div class="body">
      <div class="stats">
        <div class="stat"><div class="k mono">Wake Word</div><div class="v mono" id="stWn">-</div></div>
        <div class="stat"><div class="k mono">Active Cmds</div><div class="v mono" id="stCmds">-</div></div>
        <div class="stat"><div class="k mono">Last Match</div><div class="v mono" id="stLast">-</div></div>
        <div class="stat"><div class="k mono">Mic RMS</div><div class="v mono" id="stRms">0</div><div class="meter"><div id="rmsBar"></div></div></div>
        <div class="stat"><div class="k mono">IP Address</div><div class="v mono" id="stIp">-</div></div>
        <div class="stat"><div class="k mono">Free PSRAM</div><div class="v mono" id="stMem">-</div></div>
      </div>

      <div id="errBanner" class="err mono"></div>

      <div class="card" style="margin-bottom:13px">
        <div class="rb">
          <div><div class="clbl mono">LIVE SIGNAL ANALYZER</div><div class="csub">Real-time INMP441 I2S microphone RMS envelope</div></div>
          <div class="row">
            <span class="chip mono" id="micPeakTxt">Peak: 0</span>
            <span class="chip hi mono" id="micRmsTxt">RMS: 0</span>
            <button class="btn gh sm" onclick="testMic()">Run Mic Test</button>
          </div>
        </div>
        <canvas id="micGraph" width="960" height="106"></canvas>
        <div id="micDiag" class="diag"></div>
      </div>

      <div id="tab-cmds" class="panel active">
        <div class="card">
          <div class="rb">
            <div><div class="clbl mono">CUSTOM VOICE COMMANDS</div><div class="csub">Say "Alexa" then speak any phrase below (max 80, live reload)</div></div>
            <div class="row">
              <button class="btn pri sm" onclick="addCmd()">+ Add Command</button>
              <button class="btn gh sm" onclick="expJson()">Export</button>
              <button class="btn gh sm" onclick="$('impF').click()">Import</button>
              <input id="impF" type="file" accept=".json" style="display:none" onchange="impJson(this)">
              <button class="btn gh sm" onclick="loadConfig()">Reload</button>
              <button class="btn dng sm" onclick="resetDev()">Factory Reset</button>
            </div>
          </div>
          <div class="cmd-h mono"><span>#</span><span>PHRASE</span><span>ACTION</span><span>PARAMETERS</span><span class="ar">CONTROLS</span></div>
          <div id="cmdList" class="cmds"></div>
        </div>
      </div>

      <div id="tab-hw" class="panel">
        <div class="card">
          <div class="clbl mono">MIC &amp; DETECTION SETTINGS</div>
          <div class="gt mono">DEVICE &amp; I2S PINOUT</div>
          <div class="fg">
            <div><label>Device Name</label><input id="f_dev"></div>
            <div><label>BCLK GPIO</label><input id="f_bclk" type="number" min="0" max="48"></div>
            <div><label>WS (LRC) GPIO</label><input id="f_ws" type="number" min="0" max="48"></div>
            <div><label>DIN (DOUT) GPIO</label><input id="f_din" type="number" min="0" max="48"></div>
          </div>
          <div class="gt mono">AUDIO &amp; RECOGNITION</div>
          <div class="fg">
            <div><label>Mic Gain (%)</label><input id="f_gain" type="number" min="10" max="500"></div>
            <div><label>Timeout (ms)</label><input id="f_timeout" type="number" min="2000" max="20000"></div>
            <div><label>Min Confidence</label><input id="f_prob" type="number" step="0.01" min="0.05" max="0.99"></div>
            <div><label>Continuous Mode</label><select id="f_cont"><option value="true">Enabled</option><option value="false">Single Command</option></select></div>
            <div><label>Wake Mode (Reboot)</label><select id="f_wmode"><option value="0">Sensitive (90)</option><option value="1">Strict (95)</option></select></div>
          </div>
          <div class="gt mono">MULTI-OUTPUT STATUS FEEDBACK (COMBINE ANY!)</div>
          <div class="fg">
            <div><label>WS2812 RGB</label><select id="fb_re"><option value="true">On</option><option value="false">Off</option></select></div>
            <div><label>WS2812 Pin</label><input id="fb_rp" type="number" min="-1" max="48" value="48"></div>
            <div><label>Normal LED</label><select id="fb_ge"><option value="false">Off</option><option value="true">On</option></select></div>
            <div><label>LED Pin</label><input id="fb_gp" type="number" min="-1" max="48" value="-1"></div>
            <div><label>Wake LED</label><input id="fb_pw" type="number" min="-1" max="48" value="-1"></div>
            <div><label>Listen LED</label><input id="fb_pl" type="number" min="-1" max="48" value="-1"></div>
            <div><label>OK LED</label><input id="fb_po" type="number" min="-1" max="48" value="-1"></div>
            <div><label>Night Mode</label><select id="fb_nm"><option value="false">Off</option><option value="true">On</option></select></div>
            <div><label>Wake Color</label><input id="fb_cw" type="color" value="#00e5ff"></div>
            <div><label>Listen Color</label><input id="fb_cl" type="color" value="#0055ff"></div>
            <div><label>OK Color</label><input id="fb_co" type="color" value="#00ff66"></div>
            <div><label>Error Color</label><input id="fb_ce" type="color" value="#ff2233"></div>
            <div><label>Timeout Color</label><input id="fb_ct" type="color" value="#ff8800"></div>
            <div><label>Buzzer</label><select id="f_chm"><option value="false">Off</option><option value="true">On</option></select></div>
            <div><label>Buzzer Pin</label><input id="f_bz" type="number" min="-1" max="48" value="-1"></div>
          </div>
          <div class="row" style="margin-top:6px">
            <button class="btn gh sm" onclick="testFb(1)">Test Wake</button>
            <button class="btn gh sm" onclick="testFb(2)">Test Listen</button>
            <button class="btn ok sm" onclick="testFb(3)">Test OK</button>
            <button class="btn dng sm" onclick="testFb(4)">Test Err</button>
            <button class="btn gh sm" onclick="testFb(5)">Test Timeout</button>
          </div>
          <input id="f_sled" type="hidden" value="48"><select id="f_stype" style="display:none"><option value="ws2812">ws2812</option><option value="gpio">gpio</option><option value="none">none</option></select>
          <div class="gt mono">VOICEPRINT LOCK (OWNER ONLY · AUTO-LEARN)</div>
          <div class="fg">
            <div><label>Status</label><div class="chip mono" id="spkStTxt">Guest (0/5)</div></div>
            <div><label>Mode</label><select id="f_spk_m"><option value="0">Off (Guest)</option><option value="1">Medium (72%)</option><option value="2">Strict (82%)</option></select></div>
            <div><label>Auto-Learn</label><select id="f_spk_a"><option value="true">On (&ge;86%)</option><option value="false">Off</option></select></div>
            <div><label>Profile Lock</label><select id="f_spk_l"><option value="false">Unlocked</option><option value="true">Frozen</option></select></div>
          </div>
          <div class="row" style="margin-top:8px">
            <button class="btn pri sm" onclick="spkEnroll()">Enroll Sample</button>
            <button class="btn ok sm" onclick="spkSave()">Apply Voice Lock</button>
            <button class="btn dng sm" onclick="spkReset()">Reset Print</button>
          </div>
          <div class="hint">Avoid GPIOs 26&ndash;37 (reserved for Flash/Octal PSRAM). Mic pin changes require reboot.</div>
          <div class="row" style="margin-top:14px">
            <button class="btn pri" onclick="saveConfig()">Save Settings</button>
            <button class="btn gh" onclick="rebootDev()">Reboot ESP32</button>
            <button class="btn dng" onclick="resetDev()">Factory Reset</button>
          </div>
        </div>
      </div>

      <div id="tab-wifi" class="panel">
        <div class="card">
          <div class="clbl mono">WI-FI ACCESS POINT &amp; ROUTER</div>
          <div class="fg" style="margin-top:12px">
            <div><label>Hotspot (AP) SSID</label><input id="f_ap_ssid"></div>
            <div><label>Hotspot Password (min 8 / empty)</label><input id="f_ap_pass" type="text"></div>
            <div><label>Home Wi-Fi (STA) SSID</label><input id="f_sta_ssid" placeholder="Optional"></div>
            <div><label>Home Wi-Fi Password</label><input id="f_sta_pass" type="password"></div>
          </div>
          <div class="hint">After saving Wi-Fi changes, reboot ESP32. AP stays available at <b>http://192.168.4.1</b>.</div>
          <div class="row" style="margin-top:14px">
            <button class="btn pri" onclick="saveConfig()">Save Wi-Fi</button>
            <button class="btn gh" onclick="rebootDev()">Reboot ESP32</button>
          </div>
        </div>
      </div>

      <div id="tab-nodes" class="panel">
        <div class="card">
          <div class="rb">
            <div><div class="clbl mono">ESP-NOW REMOTE NODES</div><div class="csub">Create nodes, check live Online/Offline status &amp; copy custom <code>.ino</code> sketch</div></div>
            <div class="row">
              <span class="chip mono" id="nHubTxt">HUB: --</span>
              <button class="btn gh sm" onclick="loadNodes()">Refresh</button>
              <button class="btn pri sm" onclick="addNode()">+ Create Node</button>
              <button class="btn ok sm" onclick="saveConfig()">Save</button>
            </div>
          </div>
          <div id="nGrid" style="display:grid;grid-template-columns:repeat(auto-fill,minmax(280px,1fr));gap:10px;margin-top:12px"></div>
          <div id="nDisc" style="margin-top:12px"></div>
        </div>
      </div>

      <div id="tab-logs" class="panel">
        <div class="card">
          <div class="rb">
            <div><div class="clbl mono">LIVE RECOGNITION LOG</div><div class="csub">Recent wake words, matches, low-confidence hits and timeouts</div></div>
            <button class="btn gh sm" onclick="pollEvents()">Refresh</button>
          </div>
          <div id="evList" class="evs"></div>
        </div>
      </div>

      <div id="tab-led" class="panel">
        <div class="card">
          <div class="rb">
            <div><div class="clbl mono">WLED EFFECTS &amp; MUSIC SYNC</div><div class="csub">Customize strip GPIO, LED count (1&ndash;300), effects and INMP441 audio reactive sync</div></div>
            <div class="row">
              <button id="l_pwr_btn" class="btn ok sm" onclick="toggleLedPower()">Power: OFF</button>
              <button class="btn pri sm" onclick="applyLed()">Apply Live</button>
            </div>
          </div>
          <div class="gt mono">STRIP HARDWARE</div>
          <div class="fg">
            <div><label>Strip Data GPIO</label><input id="l_pin" type="number" min="0" max="48"></div>
            <div><label>LED Count (1-300)</label><input id="l_num" type="number" min="1" max="300"></div>
            <div><label>Effect Mode</label><select id="l_fx" onchange="applyLed()"></select></div>
            <div><label>Primary Color</label><input id="l_col" type="color" value="#00ff88" oninput="applyLed()"></div>
          </div>
          <div class="gt mono">EFFECT PARAMETERS &amp; MUSIC SYNC</div>
          <div class="fg">
            <div><label>Brightness (0-255)</label><input id="l_bri" type="range" min="0" max="255" oninput="applyLed()"></div>
            <div><label>Speed (0-255)</label><input id="l_spd" type="range" min="0" max="255" oninput="applyLed()"></div>
            <div><label>Intensity (0-255)</label><input id="l_int" type="range" min="0" max="255" oninput="applyLed()"></div>
            <div><label>Music Sync (Modulate)</label><select id="l_ms" onchange="applyLed()"><option value="false">Disabled</option><option value="true">Enabled (Audio Reactive)</option></select></div>
            <div><label>Music Gain (%)</label><input id="l_mg" type="number" min="10" max="400" value="100"></div>
          </div>
          <div class="hint">Avoid GPIOs 26&ndash;37. Click <b>Save &amp; Apply Live</b> in header to persist LED strip config across reboots.</div>
        </div>
      </div>
    </div>
  </div>
</div>
<div id="toast" class="toast"></div>
<script>
(()=>{const _f=window.fetch.bind(window);window.fetch=async(u,o)=>{const isApi=typeof u==='string'&&u.startsWith('/api/');if(!isApi)return _f(u,o);o=Object.assign({},o);const h=new Headers(o.headers||{});let t='';try{t=localStorage.getItem('ov_tok')||''}catch(_){}if(t)h.set('X-OffVoice-Token',t);o.headers=h;let r=await _f(u,o);if(r.status===401){const p=prompt('Enter OffVoice Hub API PIN:');if(p!==null){try{localStorage.setItem('ov_tok',p)}catch(_){}h.set('X-OffVoice-Token',p);o.headers=h;r=await _f(u,o)}}return r}})();
let cfg=null;const MAX_C=80;
const micBuf=new Array(60).fill(0);let micPk=0;
const $=id=>document.getElementById(id);
const esc=s=>String(s??'').replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/"/g,'&quot;');
const gpal=()=>{const s=getComputedStyle(document.documentElement);return{ac:s.getPropertyValue('--ac').trim(),dg:s.getPropertyValue('--dg').trim(),ok:s.getPropertyValue('--ok').trim(),wn:s.getPropertyValue('--wn').trim(),bi:s.getPropertyValue('--bi').trim(),bl:s.getPropertyValue('--bl').trim(),bm:s.getPropertyValue('--bm').trim(),bh:s.getPropertyValue('--bh').trim()}};
function setTheme(t){
  const v=['green','amber','ice'].includes(t)?t:'green';
  document.documentElement.setAttribute('data-theme',v);
  document.querySelectorAll('[data-th]').forEach(b=>b.classList.toggle('active',b.dataset.th===v));
  try{localStorage.setItem('vs_crt_theme',v)}catch(_){}
  renderBars();
}
function renderBars(){
  const c=$('micGraph');if(!c)return;
  const ctx=c.getContext('2d'),w=c.width,h=c.height,p=gpal(),lv=micBuf[micBuf.length-1]||0;
  $('micPeakTxt').textContent='Peak: '+Math.round(micPk);
  $('micRmsTxt').textContent='RMS: '+Math.round(lv);
  ctx.clearRect(0,0,w,h);
  const mx=Math.max(600,micPk*1.15,...micBuf),gap=4,bw=Math.max(4,(w-gap*micBuf.length)/micBuf.length);
  for(let i=0;i<micBuf.length;i++){
    const v=micBuf[i],n=Math.min(1,v/mx),bh=Math.max(3,n*h*0.82),x=i*(bw+gap)+2,y=h/2-bh/2;
    if(n>.72){ctx.fillStyle=p.bh;ctx.shadowColor=p.bh;ctx.shadowBlur=9}
    else if(n>.35){ctx.fillStyle=p.bm;ctx.shadowColor=p.bm;ctx.shadowBlur=6}
    else if(v>10){ctx.fillStyle=p.bl;ctx.shadowBlur=0}
    else{ctx.fillStyle=p.bi;ctx.shadowBlur=0}
    ctx.beginPath();if(ctx.roundRect)ctx.roundRect(x,y,bw,bh,3);else ctx.rect(x,y,bw,bh);ctx.fill();
  }
  ctx.shadowBlur=0;
}
function drawGraph(v){micBuf.push(v);if(micBuf.length>60)micBuf.shift();micPk=v>micPk?v:Math.max(0,micPk*.96);renderBars()}
try{setTheme(localStorage.getItem('vs_crt_theme')||'green')}catch(_){setTheme('green')}
const FX_NAMES=['Solid','Blink','Breathe','Color Wipe','Rainbow','Rainbow Cycle','Theater Chase','Scanner','Comet','Fire 2012','Sparkle','Twinkle','Color Waves','Music: VU Meter','Music: Bass Pulse','Music: Freq Spectrum','Music: Beat Strobe'];
const TYPES=[['gpio_high','GPIO HIGH'],['gpio_low','GPIO LOW'],['gpio_toggle','GPIO TOGGLE'],['gpio_pulse','GPIO PULSE'],['pwm','LED PWM (%)'],['servo','Servo Angle'],['buzzer','Buzzer Beep'],['rgb','WS2812 RGB'],['wled','WLED Effect'],['espnow','ESP-NOW Remote'],['scene','Scene / Macro'],['log_only','Log Only']];
const EN_OPS=[[0,'OFF'],[1,'ON'],[2,'TOGGLE'],[3,'PULSE'],[4,'PWM %'],[5,'SERVO']];
let ledState={power:false,pin:48,num_leds:1,brightness:140,effect:5,speed:128,intensity:128,r:0,g:255,b:136,music_sync:false,music_gain:100};
function toast(msg,ok=true){const t=$('toast'),p=gpal();t.textContent=msg;t.style.borderColor=ok?p.ac:p.dg;t.style.display='block';clearTimeout(window._tt);window._tt=setTimeout(()=>t.style.display='none',3200)}
function showTab(name,el,ti,de){
  document.querySelectorAll('.panel').forEach(p=>p.classList.remove('active'));
  document.querySelectorAll('.tab').forEach(t=>t.classList.remove('active'));
  $('tab-'+name).classList.add('active');el.classList.add('active');
  if(ti)$('wsT').textContent=ti;if(de)$('wsD').textContent=de;
}
function pf(l,h){return `<div class="pf"><span>${l}</span>${h}</div>`}
function paramHtml(i,a){
  const pin=pf('GPIO',`<input type="number" min="0" max="48" value="${a.pin??2}" oninput="updAct(${i},'pin',this.value)">`);
  if(a.type==='log_only')return `<span class="hint" style="margin:0">Logs event only</span>`;
  if(a.type==='pwm')return `<div class="mini">${pin}${pf('Duty %',`<input type="number" min="0" max="100" value="${a.value??100}" oninput="updAct(${i},'value',this.value)">`)}</div>`;
  if(a.type==='servo')return `<div class="mini">${pin}${pf('Angle',`<input type="number" min="0" max="180" value="${a.angle??90}" oninput="updAct(${i},'angle',this.value)">`)}</div>`;
  if(a.type==='gpio_pulse')return `<div class="mini">${pin}${pf('Pulse ms',`<input type="number" min="20" max="10000" value="${a.duration_ms??300}" oninput="updAct(${i},'duration_ms',this.value)">`)}</div>`;
  if(a.type==='buzzer')return `<div class="mini">${pin}${pf('Freq Hz',`<input type="number" min="100" max="10000" value="${a.freq_hz??2000}" oninput="updAct(${i},'freq_hz',this.value)">`)}${pf('Time ms',`<input type="number" min="20" max="5000" value="${a.duration_ms??200}" oninput="updAct(${i},'duration_ms',this.value)">`)}</div>`;
  if(a.type==='rgb'){
    const hex='#'+[a.r||0,a.g||0,a.b||0].map(x=>Math.max(0,Math.min(255,+x||0)).toString(16).padStart(2,'0')).join('');
    return `<div class="mini">${pin}${pf('Color',`<input type="color" value="${hex}" oninput="updColor(${i},this.value)">`)}${pf('LEDs',`<input type="number" min="1" max="300" value="${a.num_leds??1}" oninput="updAct(${i},'num_leds',this.value)">`)}</div>`;
  }
  if(a.type==='wled'){
    const hex='#'+[a.r||0,a.g||0,a.b||0].map(x=>Math.max(0,Math.min(255,+x||0)).toString(16).padStart(2,'0')).join('');
    const opts=FX_NAMES.map((n,idx)=>`<option value="${idx}" ${(a.effect??0)===idx?'selected':''}>${n}</option>`).join('');
    return `<div class="mini">${pf('Effect',`<select onchange="updAct(${i},'effect',this.value)">${opts}</select>`)}${pf('Bri',`<input type="number" min="0" max="255" value="${a.value??160}" oninput="updAct(${i},'value',this.value)">`)}${pf('Color',`<input type="color" value="${hex}" oninput="updColor(${i},this.value)">`)}${pf('Sync',`<input type="checkbox" ${a.music_sync?'checked':''} onchange="cfg.commands[${i}].action.music_sync=this.checked">`)}</div>`;
  }
  if(a.type==='scene'){const so=(cfg?.scenes||[]).map(s=>`<option value="${s.id}" ${(a.value??0)===s.id?'selected':''}>#${s.id} ${esc(s.name)}</option>`).join('')||'<option value="0">None</option>';return `<div class="mini">${pf('Scene',`<select onchange="updAct(${i},'value',this.value)">${so}</select>`)}</div>`}
  if(a.type==='espnow'){
    const op=a.op??1,nid=a.node_id??0,opts=EN_OPS.map(([k,n])=>`<option value="${k}" ${op===k?'selected':''}>${n}</option>`).join('');
    const nopts=`<option value="0" ${nid===0?'selected':''}>All Nodes</option>`+((cfg?.nodes||[]).map(n=>`<option value="${n.id}" ${nid===n.id?'selected':''}>${esc(n.name||'Node '+n.id)}</option>`).join(''));
    const ex=op===4?pf('Duty %',`<input type="number" min="0" max="100" value="${a.value??100}" oninput="updAct(${i},'value',this.value)">`):op===5?pf('Angle',`<input type="number" min="0" max="180" value="${a.angle??90}" oninput="updAct(${i},'angle',this.value)">`):op===3?pf('ms',`<input type="number" min="20" max="10000" value="${a.duration_ms??300}" oninput="updAct(${i},'duration_ms',this.value)">`):'';
    return `<div class="mini">${pf('Node',`<select onchange="updAct(${i},'node_id',this.value)">${nopts}</select>`)}${pf('Pin',`<input type="number" min="0" max="48" value="${a.pin??2}" oninput="updAct(${i},'pin',this.value)">`)}${pf('Op',`<select onchange="updAct(${i},'op',this.value);renderCmds()">${opts}</select>`)}${ex}</div>`;
  }
  return `<div class="mini">${pin}</div>`;
}
function renderCmds(){
  const list=$('cmdList');list.innerHTML='';if(!cfg)return;
  (cfg.commands||[]).forEach((c,i)=>{
    const d=document.createElement('div');d.className='cmd'+(c.enabled?'':' dis');
    d.innerHTML=`<div class="cnum mono">${String(i+1).padStart(2,'0')}</div><div><input value="${esc(c.phrase||'')}" placeholder="e.g. turn on blue" oninput="cfg.commands[${i}].phrase=this.value"></div><div><select onchange="cfg.commands[${i}].action.type=this.value;if(this.value==='scene')cfg.commands[${i}].action.value=cfg.scenes?.[0]?.id||1;renderCmds()">${TYPES.map(([k,v])=>`<option value="${k}" ${c.action.type===k?'selected':''}>${v}</option>`).join('')}</select></div><div>${paramHtml(i,c.action)}</div><div class="cact"><button class="btn sm ok" onclick="testCmd(${i})">Test</button><button class="btn sm ${c.enabled?'on':'off'}" onclick="cfg.commands[${i}].enabled=!cfg.commands[${i}].enabled;renderCmds()">${c.enabled?'On':'Off'}</button><button class="btn sm dng" onclick="cfg.commands.splice(${i},1);renderCmds()">&#x2715;</button></div>`;
    list.appendChild(d);
  });
}
function updAct(i,k,v){if(v!=='')cfg.commands[i].action[k]=Number(v)}
function updColor(i,hex){cfg.commands[i].action.r=parseInt(hex.slice(1,3),16)||0;cfg.commands[i].action.g=parseInt(hex.slice(3,5),16)||0;cfg.commands[i].action.b=parseInt(hex.slice(5,7),16)||0}
function addCmd(){
  if(!cfg)return;
  if((cfg.commands||[]).length>=MAX_C){toast('Maximum 80 commands allowed',false);return}
  const mx=(cfg.commands||[]).reduce((m,c)=>Math.max(m,c.id||0),0);
  cfg.commands.push({id:mx+1,phrase:'new command',enabled:true,action:{type:'gpio_toggle',pin:2,value:100,angle:90,freq_hz:2000,duration_ms:250,r:0,g:255,b:0,num_leds:1,effect:0,speed:128,intensity:128,music_sync:false,op:1,node_id:0,mac:''}});
  renderCmds();
}
function fillLedForm(l){
  if(!l)return;ledState=Object.assign({},ledState,l);
  const fxSel=$('l_fx');if(fxSel&&!fxSel.options.length){fxSel.innerHTML=FX_NAMES.map((n,idx)=>`<option value="${idx}">${n}</option>`).join('')}
  $('l_pin').value=l.pin??48;$('l_num').value=l.num_leds??1;$('l_fx').value=l.effect??5;
  $('l_bri').value=l.brightness??140;$('l_spd').value=l.speed??128;$('l_int').value=l.intensity??128;
  $('l_ms').value=String(!!l.music_sync);$('l_mg').value=l.music_gain??100;
  $('l_col').value='#'+[l.r||0,l.g||255,l.b||136].map(x=>Math.max(0,Math.min(255,+x||0)).toString(16).padStart(2,'0')).join('');
  const pb=$('l_pwr_btn');if(pb){pb.textContent='Power: '+(l.power?'ON':'OFF');pb.className='btn sm '+(l.power?'ok':'dng')}
}
async function loadLed(){try{const r=await fetch('/api/led');const d=await r.json();fillLedForm(d)}catch(e){}}
async function applyLed(){
  const hex=$('l_col').value||'#00ff88';
  ledState.pin=+$('l_pin').value;ledState.num_leds=+$('l_num').value;ledState.effect=+$('l_fx').value;
  ledState.brightness=+$('l_bri').value;ledState.speed=+$('l_spd').value;ledState.intensity=+$('l_int').value;
  ledState.r=parseInt(hex.slice(1,3),16)||0;ledState.g=parseInt(hex.slice(3,5),16)||0;ledState.b=parseInt(hex.slice(5,7),16)||0;
  ledState.music_sync=$('l_ms').value==='true';ledState.music_gain=+$('l_mg').value;
  try{
    const r=await fetch('/api/led',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(ledState)});
    const d=await r.json();if(!d.ok)toast('LED error: '+(d.error||'failed'),false);
  }catch(e){}
}
function toggleLedPower(){ledState.power=!ledState.power;const pb=$('l_pwr_btn');if(pb){pb.textContent='Power: '+(ledState.power?'ON':'OFF');pb.className='btn sm '+(ledState.power?'ok':'dng')}applyLed()}
function fillForms(){
  $('devTitle').textContent=cfg.device_name||'OffVoice S3';
  $('f_dev').value=cfg.device_name||'';
  $('f_bclk').value=cfg.mic.bclk;$('f_ws').value=cfg.mic.ws;$('f_din').value=cfg.mic.din;$('f_gain').value=cfg.mic.gain_pct;
  $('f_timeout').value=cfg.sr.listen_timeout_ms;$('f_prob').value=cfg.sr.min_prob;
  $('f_cont').value=String(cfg.sr.continuous);if($('f_wmode'))$('f_wmode').value=String(cfg.sr.wake_mode??0);$('f_sled').value=cfg.sr.status_led_pin;$('f_stype').value=cfg.sr.status_led_type;if($('f_bz'))$('f_bz').value=cfg.sr.buzzer_pin??-1;if($('f_chm'))$('f_chm').value=String(!!cfg.sr.chime_enabled);
  $('f_ap_ssid').value=cfg.wifi.ap_ssid||'';$('f_ap_pass').value=cfg.wifi.ap_pass||'';
  $('f_sta_ssid').value=cfg.wifi.sta_ssid||'';$('f_sta_pass').value=cfg.wifi.sta_pass||'';
  if(cfg.led)fillLedForm(Object.assign({},cfg.led,{power:ledState.power}));
  const fb=cfg.fb||{};if($('fb_re')){$('fb_re').value=String(fb.rgb_en??true);$('fb_rp').value=fb.rgb_pin??48;$('fb_ge').value=String(!!fb.gpio_en);$('fb_gp').value=fb.gpio_pin??-1;$('fb_pw').value=fb.pin_wake??-1;$('fb_pl').value=fb.pin_listen??-1;$('fb_po').value=fb.pin_ok??-1;$('fb_nm').value=String(!!fb.night_mode);$('fb_cw').value=fb.wake_color||'#00e5ff';$('fb_cl').value=fb.listen_color||'#0055ff';$('fb_co').value=fb.ok_color||'#00ff66';$('fb_ce').value=fb.err_color||'#ff2233';$('fb_ct').value=fb.timeout_color||'#ff8800';if($('f_chm'))$('f_chm').value=String(fb.buzzer_en??!!cfg.sr.chime_enabled);if($('f_bz'))$('f_bz').value=fb.buzzer_pin??cfg.sr.buzzer_pin??-1}
  renderCmds();
}
function collectForms(){
  cfg.device_name=$('f_dev').value.trim()||'OffVoice S3';
  cfg.mic={bclk:+$('f_bclk').value,ws:+$('f_ws').value,din:+$('f_din').value,gain_pct:+$('f_gain').value};
  cfg.sr={listen_timeout_ms:+$('f_timeout').value,min_prob:+$('f_prob').value,continuous:$('f_cont').value==='true',wake_mode:$('f_wmode')?+$('f_wmode').value:0,status_led_pin:+$('f_sled').value,status_led_type:$('f_stype').value,buzzer_pin:$('f_bz')?+$('f_bz').value:-1,chime_enabled:$('f_chm')?$('f_chm').value==='true':false};
  cfg.fb={rgb_en:$('fb_re')?.value==='true',rgb_pin:+($('fb_rp')?.value??48),wake_color:$('fb_cw')?.value||'#00e5ff',listen_color:$('fb_cl')?.value||'#0055ff',ok_color:$('fb_co')?.value||'#00ff66',err_color:$('fb_ce')?.value||'#ff2233',timeout_color:$('fb_ct')?.value||'#ff8800',gpio_en:$('fb_ge')?.value==='true',gpio_pin:+($('fb_gp')?.value??-1),pin_wake:+($('fb_pw')?.value??-1),pin_listen:+($('fb_pl')?.value??-1),pin_ok:+($('fb_po')?.value??-1),buzzer_en:$('f_chm')?.value==='true',buzzer_pin:+($('f_bz')?.value??-1),chime_wake:true,chime_ok:true,chime_err:true,chime_timeout:false,wake_hz:1950,ok_hz:2200,err_hz:620,timeout_hz:900,night_mode:$('fb_nm')?.value==='true'};
  cfg.wifi={ap_ssid:$('f_ap_ssid').value.trim(),ap_pass:$('f_ap_pass').value,sta_ssid:$('f_sta_ssid').value.trim(),sta_pass:$('f_sta_pass').value};
  const hex=$('l_col').value||'#00ff88';
  cfg.led={pin:+$('l_pin').value,num_leds:+$('l_num').value,brightness:+$('l_bri').value,effect:+$('l_fx').value,speed:+$('l_spd').value,intensity:+$('l_int').value,r:parseInt(hex.slice(1,3),16)||0,g:parseInt(hex.slice(3,5),16)||0,b:parseInt(hex.slice(5,7),16)||0,music_sync:$('l_ms').value==='true',music_gain:+$('l_mg').value};
}
let nodesSt={hub_mac:'',channel:1,nodes:[],discovered:[]};
function expJson(){if(!cfg)return;collectForms();const b=new Blob([JSON.stringify(cfg,null,2)],{type:'application/json'}),a=document.createElement('a');a.href=URL.createObjectURL(b);a.download='offvoice-backup.json';a.click();URL.revokeObjectURL(a.href);toast('Backup downloaded')}
async function impJson(el){const f=el.files?.[0];if(!f)return;try{const d=JSON.parse(await f.text());if(!Array.isArray(d.commands))throw 0;cfg=d;cfg.nodes=cfg.nodes||[];cfg.scenes=cfg.scenes||[];fillForms();renderNodes();toast('Loaded backup! Click Save.')}catch(e){toast('Invalid backup JSON',false)}el.value=''}
function normNode(n){if(!n.board)n.board='esp32s3';if(typeof n.boot_mode!=='number')n.boot_mode=0;if(typeof n.master_btn_pin!=='number')n.master_btn_pin=-1;if(!Array.isArray(n.channels)||!n.channels.length)n.channels=[{pin:n.default_pin??4,btn_pin:13,timer_s:0,label:'Light'}];n.channels.forEach(c=>{if(typeof c.timer_s!=='number')c.timer_s=0});n.default_pin=n.channels[0].pin;return n}
function nodeConflicts(n){
  normNode(n);const e=[],u=new Map(),bd=n.board,mx=bd==='esp8266'?16:(bd==='esp32c3'?21:(bd==='esp32'?39:48));
  const res=p=>(bd==='esp32s3'&&p>=26&&p<=37)||((bd==='esp32'||bd==='esp8266')&&p>=6&&p<=11)||(bd==='esp32c3'&&p>=12&&p<=17);
  (n.channels||[]).forEach((c,i)=>{
    const p=+c.pin,bp=+c.btn_pin;
    if(isNaN(p)||p<0||p>mx)e.push(`CH${i+1} invalid GPIO ${c.pin}`);
    else if(res(p)||(bd==='esp32'&&p>=34&&p<=39))e.push(`CH${i+1} GPIO ${p} reserved/in-only(${bd})`);
    else if(u.has(p))e.push(`Conflict: GPIO ${p} (${u.get(p)} & CH${i+1})`);
    else u.set(p,`CH${i+1}`);
    if(bp!==-1&&!isNaN(bp)){
      if(bp<0||bp>mx||res(bp))e.push(`CH${i+1} Btn ${bp} invalid/reserved`);
      else if(u.has(bp))e.push(`Conflict: GPIO ${bp} (${u.get(bp)} & CH${i+1} Btn)`);
      else u.set(bp,`CH${i+1} Btn`);
    }
  });
  if(n.master_btn_pin!==-1&&(n.master_btn_pin<0||n.master_btn_pin>mx||res(n.master_btn_pin)||u.has(n.master_btn_pin)))e.push(`Master Btn GPIO ${n.master_btn_pin} conflict/invalid`);
  return e;
}
function nodeIno(nd){
  normNode(nd);
  const hm=nodesSt.hub_mac||'68:9D:D2:C3:48:C8',ch=nodesSt.channel||1,nm=String(nd.name||'Node '+nd.id).replace(/"/g,'');
  const mb=/^([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2})$/.exec(hm);
  const b=mb?mb.slice(1).map(x=>'0x'+x.toUpperCase()).join(','):'0xFF,0xFF,0xFF,0xFF,0xFF,0xFF';
  const rows=nd.channels.map(c=>`{${+c.pin},${+(c.btn_pin??-1)},${+(c.timer_s??0)}UL,"${String(c.label||'Relay').replace(/"/g,'')}",0,0,0,1,1,0}`).join(',');
  return `#include <Arduino.h>\n#include <WiFi.h>\n#include <esp_now.h>\n#include <esp_wifi.h>\n#include <ArduinoJson.h>\n#include <Preferences.h>\n#define NODE_ID ${nd.id}\n#define NODE_NAME "${nm}"\n#define DEFAULT_CHANNEL ${ch}\n#define RELAY_ACTIVE_LOW ${nd.active_low?1:0}\n#define BOOT_MODE ${nd.boot_mode}\n#define MASTER_BTN_PIN ${nd.master_btn_pin??-1}\nconst uint8_t BCAST_MAC[6]={0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};const uint8_t HUB_MAC[6]={${b}};Preferences gp;\nstruct CS{int p,bp;unsigned long ts;const char*l;bool s;unsigned long off,ao;int lb,sb;unsigned long ld;};\nstatic CS gc[]={${rows}};const int CN=sizeof(gc)/sizeof(gc[0]);static unsigned long lh=0,md=0,mda=0,mlc=0;static int ml=1,ms=1;static bool mlf=0;\nuint32_t gm(){uint32_t m=0;for(int i=0;i<CN&&i<32;i++)if(gc[i].s)m|=(1UL<<i);return m;}\nvoid sm(){if(BOOT_MODE==2)gp.putUInt("mask",gm());}\nvoid wr(CS&c,bool on,bool ps=1){c.s=on;digitalWrite(c.p,on?(RELAY_ACTIVE_LOW?0:1):(RELAY_ACTIVE_LOW?1:0));c.ao=(on&&c.ts>0)?millis()+c.ts*1000UL:0;if(ps)sm();}\nCS* fp(int p){for(int i=0;i<CN;i++)if(gc[i].p==p)return &gc[i];return 0;}\nvoid hb(){char m[128];int n=snprintf(m,sizeof(m),"{\\"v\\":1,\\"hb\\":1,\\"id\\":%d,\\"name\\":\\"%s\\",\\"st\\":%lu}",NODE_ID,NODE_NAME,(unsigned long)gm());esp_now_send(BCAST_MAC,(uint8_t*)m,n);}\nvoid allOff(){for(int i=0;i<CN;i++){gc[i].off=0;wr(gc[i],0,0);}sm();hb();}\nvoid hm(const char*j){StaticJsonDocument<256>d;if(deserializeJson(d,j))return;int id=d["id"]|0;if(id&&id!=NODE_ID)return;const char*op=d["op"]|"on";int pin=d["pin"]|gc[0].p,val=d["val"]|0,dur=d["dur"]|300;CS*c=fp(pin);if(!c)return;if(!strcmp(op,"on")){c->off=0;wr(*c,1);}else if(!strcmp(op,"off")){c->off=0;wr(*c,0);}else if(!strcmp(op,"toggle")){c->off=0;wr(*c,!c->s);}else if(!strcmp(op,"pulse")){wr(*c,1,0);c->off=millis()+constrain(dur,20,10000);}else if(!strcmp(op,"pwm")){c->off=0;analogWrite(c->p,map(constrain(val,0,100),0,100,0,255));}hb();}\n#if defined(ESP_ARDUINO_VERSION_MAJOR)&&ESP_ARDUINO_VERSION_MAJOR>=3\nvoid rx(const esp_now_recv_info_t*,const uint8_t*d,int l){\n#else\nvoid rx(const uint8_t*,const uint8_t*d,int l){\n#endif\nif(!d||l<=0||l>=240)return;char b[241];memcpy(b,d,l);b[l]=0;hm(b);}\nvoid setup(){Serial.begin(115200);gp.begin("offvoice",0);uint32_t m=BOOT_MODE==2?gp.getUInt("mask",0):0;for(int i=0;i<CN;i++){bool on=(BOOT_MODE==1)||(BOOT_MODE==2&&(m&(1UL<<i)));digitalWrite(gc[i].p,on?(RELAY_ACTIVE_LOW?0:1):(RELAY_ACTIVE_LOW?1:0));pinMode(gc[i].p,OUTPUT);gc[i].s=on;if(on&&gc[i].ts>0)gc[i].ao=millis()+gc[i].ts*1000UL;if(gc[i].bp>=0)pinMode(gc[i].bp,INPUT_PULLUP);}if(MASTER_BTN_PIN>=0)pinMode(MASTER_BTN_PIN,INPUT_PULLUP);WiFi.mode(WIFI_STA);WiFi.disconnect();esp_wifi_set_channel(DEFAULT_CHANNEL,WIFI_SECOND_CHAN_NONE);esp_now_init();esp_now_register_recv_cb(rx);esp_now_peer_info_t p={};memcpy(p.peer_addr,BCAST_MAC,6);p.channel=DEFAULT_CHANNEL;p.encrypt=false;esp_now_add_peer(&p);hb();}\nvoid loop(){unsigned long n=millis();if(n-lh>=10000){lh=n;hb();}if(MASTER_BTN_PIN>=0){int r=digitalRead(MASTER_BTN_PIN);if(r!=ml){md=n;ml=r;}if(n-md>50&&r!=ms){ms=r;if(r==0){mda=n;mlf=0;}else if(!mlf){if(mlc&&n-mlc<450){mlc=0;gc[0].off=0;wr(gc[0],!gc[0].s);hb();}else mlc=n;}}if(ms==0&&!mlf&&n-mda>=3000){mlf=1;allOff();}}for(int i=0;i<CN;i++){if(gc[i].bp>=0){int r=digitalRead(gc[i].bp);if(r!=gc[i].lb){gc[i].ld=n;gc[i].lb=r;}if(n-gc[i].ld>50&&r!=gc[i].sb){gc[i].sb=r;if(r==0){gc[i].off=0;wr(gc[i],!gc[i].s);hb();}}}if(gc[i].off&&(long)(n-gc[i].off)>=0){gc[i].off=0;wr(gc[i],0,0);hb();}if(gc[i].ao&&(long)(n-gc[i].ao)>=0){gc[i].ao=0;wr(gc[i],0);hb();}}delay(8);}\n`;
}
async function loadNodes(){try{const r=await fetch('/api/nodes');nodesSt=await r.json();renderNodes()}catch(e){}}
function addNode(){if(!cfg)return;cfg.nodes=cfg.nodes||[];if(cfg.nodes.length>=16){toast('Max 16 nodes',false);return}const mx=cfg.nodes.reduce((m,n)=>Math.max(m,n.id||0),0);cfg.nodes.push({id:mx+1,name:'Room '+(mx+1),mac:'',default_pin:4,active_low:false,channels:[{pin:4,btn_pin:13,label:'Light'},{pin:5,btn_pin:14,label:'Fan'}]});renderNodes();renderCmds()}
const MAX_CH=8,SR_P=[4,5,16,17,18,21,22,23],SB_P=[13,14,19,25];
function setNodeCh(i,n){const nd=normNode(cfg.nodes[i]);n=Math.max(1,Math.min(MAX_CH,+n||1));if(nd.channels.length>n)nd.channels.length=n;else{while(nd.channels.length<n){const u=new Set(nd.channels.flatMap(c=>[+c.pin,+c.btn_pin]));const rp=SR_P.find(p=>!u.has(p))??[2,13,14,15,19,25,38,39].find(p=>!u.has(p))??2;const bp=nd.channels.length<4?(SB_P.find(p=>!u.has(p)&&p!==rp)??-1):-1;nd.channels.push({pin:rp,btn_pin:bp,label:'Relay '+(nd.channels.length+1)})}}nd.default_pin=nd.channels[0]?.pin??4;renderNodes();renderCmds()}
function addCh(i){setNodeCh(i,normNode(cfg.nodes[i]).channels.length+1)}
function copyNodeIno(i){const nd=cfg.nodes[i];navigator.clipboard.writeText(nodeIno(nd)).then(()=>toast('Copied .ino for '+nd.name)).catch(()=>toast('Copy failed',false))}
async function testNodePin(i,pin,op){const nd=cfg.nodes[i];const r=await fetch('/api/test',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({type:'espnow',node_id:nd.id,mac:nd.mac||'',pin,op})});const d=await r.json();toast(d.ok?'Sent!':'Failed',d.ok)}
function renderNodes(){
  const g=$('nGrid');if(!g||!cfg)return;
  if($('nHubTxt'))$('nHubTxt').textContent=`HUB: ${nodesSt.hub_mac||'--'} · CH ${nodesSt.channel||1}`;
  const lm=new Map((nodesSt.nodes||[]).map(n=>[n.id,n]));
  const ns=(cfg.nodes||[]).map(normNode);
  g.innerHTML=ns.map((nd,i)=>{
    const lv=lm.get(nd.id),on=!!lv?.online,sm=+(lv?.state_mask||0),st=on?`ONLINE · ${lv.rssi}dBm · ${lv.last_seen_s}s`:(lv&&lv.last_seen_s>=0?`OFFLINE · ${lv.last_seen_s}s`:'WAITING');
    const errs=nodeConflicts(nd);
    const chs=nd.channels.map((c,ci)=>{const rs=on?`<span class="mono" style="font-size:9px;padding:1px 6px;border-radius:99px;border:1px solid ${(sm&(1<<ci))?'var(--ok)':'var(--bd)'};color:${(sm&(1<<ci))?'var(--ok)':'var(--mu)'}">${(sm&(1<<ci))?'ON':'OFF'}</span>`:'';return `<div style="margin-top:6px;padding:8px;border:1px solid var(--bd);border-radius:8px;background:var(--s1,transparent);overflow:hidden"><div class="rb" style="gap:6px;flex-wrap:wrap;margin-bottom:6px"><span class="mono" style="font-size:10px;display:flex;align-items:center;gap:6px"><b>CH${ci+1}</b>${rs}</span><span style="display:flex;gap:4px;flex-shrink:0"><button class="btn ok sm" onclick="testNodePin(${i},${c.pin},1)">ON</button><button class="btn gh sm" onclick="testNodePin(${i},${c.pin},0)">OFF</button><button class="btn gh sm" onclick="testNodePin(${i},${c.pin},2)">T</button>${nd.channels.length>1?`<button class="btn dng sm" onclick="cfg.nodes[${i}].channels.splice(${ci},1);renderNodes()">&#x2715;</button>`:''}</span></div><div style="display:grid;grid-template-columns:minmax(0,1.4fr) repeat(3,minmax(0,1fr));gap:5px"><input style="width:100%;min-width:0;box-sizing:border-box" value="${esc(c.label)}" placeholder="Label" oninput="cfg.nodes[${i}].channels[${ci}].label=this.value"><input style="width:100%;min-width:0;box-sizing:border-box" type="number" title="Relay GPIO" value="${c.pin}" onchange="cfg.nodes[${i}].channels[${ci}].pin=+this.value;if(${ci}===0)cfg.nodes[${i}].default_pin=+this.value;renderNodes()"><input style="width:100%;min-width:0;box-sizing:border-box" type="number" title="Btn GPIO (-1 off)" value="${c.btn_pin??-1}" onchange="cfg.nodes[${i}].channels[${ci}].btn_pin=+this.value;renderNodes()"><input style="width:100%;min-width:0;box-sizing:border-box" type="number" title="Auto-off s (0=off)" value="${c.timer_s??0}" onchange="cfg.nodes[${i}].channels[${ci}].timer_s=+this.value"></div></div>`}).join('');
    const chOpts=Array.from({length:MAX_CH},(_,k)=>`<option value="${k+1}" ${nd.channels.length===k+1?'selected':''}>${k+1} CH</option>`).join('');
    return `<div style="background:var(--s2);border:1px solid ${errs.length?'var(--dg)':on?'var(--ok)':'var(--bd)'};border-radius:10px;padding:12px"><div class="rb" style="margin-bottom:8px"><span><b style="color:${on?'var(--ok)':'var(--mu)'}">&#x25cf;</b> #${nd.id} <b>${esc(nd.name)}</b> <small class="mono" style="color:var(--mu)">${esc(nd.board)}</small></span><span class="mono" style="font-size:10px;color:${on?'var(--ok)':'var(--mu)'}">${st}</span></div><div class="fg"><div><label>Name</label><input value="${esc(nd.name||'')}" oninput="cfg.nodes[${i}].name=this.value;renderCmds()"></div><div><label>Board</label><select onchange="cfg.nodes[${i}].board=this.value;renderNodes()"><option value="esp32s3" ${nd.board==='esp32s3'?'selected':''}>ESP32-S3</option><option value="esp32" ${nd.board==='esp32'?'selected':''}>ESP32</option><option value="esp32c3" ${nd.board==='esp32c3'?'selected':''}>ESP32-C3</option><option value="esp8266" ${nd.board==='esp8266'?'selected':''}>ESP8266</option></select></div><div><label>MAC</label><input value="${esc(nd.mac||'')}" placeholder="Auto" oninput="cfg.nodes[${i}].mac=this.value.trim()"></div><div><label>Polarity</label><select onchange="cfg.nodes[${i}].active_low=this.value==='true'"><option value="false" ${!nd.active_low?'selected':''}>Active HIGH</option><option value="true" ${nd.active_low?'selected':''}>Active LOW</option></select></div><div><label>Power-Cut</label><select onchange="cfg.nodes[${i}].boot_mode=+this.value"><option value="0" ${nd.boot_mode===0?'selected':''}>All OFF</option><option value="1" ${nd.boot_mode===1?'selected':''}>All ON</option><option value="2" ${nd.boot_mode===2?'selected':''}>Restore</option></select></div><div><label>Master Btn</label><input type="number" min="-1" max="48" value="${nd.master_btn_pin??-1}" onchange="cfg.nodes[${i}].master_btn_pin=+this.value;renderNodes()"></div><div><label>Channels</label><select onchange="setNodeCh(${i},this.value)">${chOpts}</select></div></div><div class="rb" style="margin-top:8px"><span class="mono" style="font-size:10px;color:var(--mu)">RELAYS / BTNS / TIMER (${nd.channels.length}/${MAX_CH})</span>${nd.channels.length<MAX_CH?`<button class="btn gh sm" onclick="addCh(${i})">+ Relay</button>`:''}</div>${chs}${errs.length?`<div class="mono" style="color:var(--dg);font-size:10.5px;margin-top:6px">${errs.map(esc).join('<br>')}</div>`:''}<div class="row" style="margin-top:8px"><button class="btn pri sm" onclick="copyNodeIno(${i})">Copy .ino</button><button class="btn dng sm" onclick="cfg.nodes.splice(${i},1);renderNodes();renderCmds()">Delete</button></div></div>`;
  }).join('')||'<div class="hint">No nodes yet. Click + Create Node!</div>';
}
async function loadConfig(){try{const r=await fetch('/api/config');cfg=await r.json();cfg.nodes=cfg.nodes||[];fillForms();renderNodes()}catch(e){toast('Failed to load config',false)}}
async function saveConfig(){
  if(!cfg)return;collectForms();
  try{
    const r=await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(cfg)});
    const d=await r.json();
    if(d.ok){toast(d.reboot_required?'Saved! Reboot ESP32 for Wi-Fi/Mic changes.':'Saved & applied live to MultiNet7!');await loadConfig()}
    else toast('Error: '+(d.error||'failed'),false);
  }catch(e){toast('Save failed',false)}
}
async function testMic(){
  const box=$('micDiag');box.style.display='block';box.textContent='Testing LEFT & RIGHT I2S channels...';
  try{
    const r=await fetch('/api/mic_test');const d=await r.json(),p=gpal();
    const c=d.verdict==='OK'?p.ok:(d.verdict==='TOO_QUIET'?p.wn:p.dg);
    box.innerHTML=`<div class="rb"><strong style="color:${c}">Mic Test: ${esc(d.verdict)}</strong><span class="mono" style="color:var(--mu);font-size:11px">Gain=${esc(d.gain_pct)}%</span></div><div style="margin:5px 0;color:var(--tx2)">${esc(d.hint)}</div><div class="mono" style="font-size:11px;color:var(--mu)">L: RMS=${Number(d.left.rms).toFixed(1)} [${d.left.pcm_min},${d.left.pcm_max}] Z=${d.left.zero_pct}% | R: RMS=${Number(d.right.rms).toFixed(1)} [${d.right.pcm_min},${d.right.pcm_max}] Z=${d.right.zero_pct}%</div>`;
  }catch(e){box.textContent='Mic test failed.'}
}
async function testCmd(i){
  try{const r=await fetch('/api/test',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(cfg.commands[i].action)});const d=await r.json();toast(d.ok?'Action executed!':'Failed: '+(d.error||'err'),d.ok)}catch(e){toast('Test failed',false)}
}
async function resetDev(){if(!confirm('Reset all commands and settings to default?'))return;await fetch('/api/reset',{method:'POST'});toast('Reset complete');await loadConfig()}
async function rebootDev(){await fetch('/api/reboot',{method:'POST'});toast('Rebooting ESP32-S3...')}
async function pollStatus(){
  try{
    const r=await fetch('/api/status');const s=await r.json();
    $('stWn').textContent=s.wakenet||'-';
    $('stCmds').textContent=s.active_commands;
    $('stLast').textContent=s.last_command?`${s.last_command} (${Math.round((s.last_prob||0)*100)}%)`:'-';
    $('stRms').textContent=Math.round(s.mic_rms||0);
    $('rmsBar').style.width=Math.min(100,Math.round((s.mic_rms||0)/45))+'%';
    drawGraph(Number(s.mic_rms||0));
    $('stIp').textContent=s.sta_ip?s.sta_ip:s.ap_ip;
    $('stMem').textContent=(s.free_psram/1048576).toFixed(1)+' MB';
    const b=$('stateBadge');
    if(s.listening){b.textContent='Listening...';b.className='pill mono listen'}else{b.textContent='Ready ("Alexa")';b.className='pill mono on'}
    const eb=$('errBanner');
    if(s.reload_errors&&s.reload_errors.length){eb.style.display='block';eb.textContent='Unrecognized phrases skipped by G2P: '+s.reload_errors.join(', ')}else eb.style.display='none';
  }catch(e){$('stateBadge').textContent='Offline';$('stateBadge').className='pill mono'}
}
async function pollEvents(){
  try{
    const r=await fetch('/api/events');const arr=await r.json();
    $('evList').innerHTML=arr.map(e=>`<div class="ev ${esc(e.kind)}"><div><span class="k">${esc(e.kind)}</span><b>${esc(e.text||'')}</b></div><div class="mono" style="font-size:11px;color:var(--mu)">${e.prob?Math.round(e.prob*100)+'% ':''}${Math.round(e.ts_ms/1000)}s</div></div>`).join('')||'<div class="hint">No events yet.</div>';
  }catch(e){}
}
async function testFb(st){await fetch('/api/test',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({type:'feedback',value:st})})}
async function loadSpk(){try{const r=await fetch('/api/speaker');const s=await r.json();if($('spkStTxt'))$('spkStTxt').textContent=s.enrolling?'SPEAK NOW...':(s.enrolled?`ON (${s.samples}/${s.target_samples}) · ${Math.round((s.last_score||0)*100)}%`:`Guest (${s.samples}/${s.target_samples})`);if($('f_spk_m'))$('f_spk_m').value=String(s.mode??0);if($('f_spk_a'))$('f_spk_a').value=String(!!s.auto_learn);if($('f_spk_l'))$('f_spk_l').value=String(!!s.locked)}catch(e){}}
async function spkEnroll(){const r=await fetch('/api/speaker/enroll',{method:'POST'});const d=await r.json();toast(d.ok?'Speak normally for 2.8s!':'Failed',d.ok);if($('spkStTxt'))$('spkStTxt').textContent='SPEAK NOW...';setTimeout(loadSpk,3100)}
async function spkSave(){const r=await fetch('/api/speaker',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({mode:+$('f_spk_m').value,auto_learn:$('f_spk_a').value==='true',locked:$('f_spk_l').value==='true'})});const d=await r.json();toast(d.ok?'Voice Lock saved!':'Failed',d.ok);loadSpk()}
async function spkReset(){if(!confirm('Reset voiceprint?'))return;const r=await fetch('/api/speaker/reset',{method:'POST'});const d=await r.json();toast(d.ok?'Voiceprint reset':'Failed',d.ok);loadSpk()}
loadConfig();loadNodes();loadSpk();pollStatus();pollEvents();
setInterval(pollStatus,250);setInterval(pollEvents,2500);setInterval(loadNodes,4000);
</script>
</body>
</html>
)rawliteral";
