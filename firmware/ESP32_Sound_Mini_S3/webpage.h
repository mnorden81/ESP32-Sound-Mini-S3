// webpage.h - Weboberflaeche des Sound Mini (HTML/CSS/JS), lesbare Quelle.
// Wird NICHT direkt eingebunden: tools/webpage_gz.py erzeugt daraus
// webpage_gz.h (gzip), die Firmware sendet nur diese Fassung (v0.21, spart
// rund 50 KB Flash). Der Pruefstand liest die Seite von hier.
// Nach jeder Aenderung:  python3 tools/webpage_gz.py
#pragma once
#include <Arduino.h>
static const char RCSOUND_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Sound Mini</title>
<style>
:root{
--bg:#0d1117;--surf:#161b22;--surf2:#21262d;
--border:#30363d;--accent:#4493f8;--green:#3fb950;
--yellow:#d29922;--red:#f85149;--text:#e6edf3;
--sub:#8b949e;--r:8px;--mono:'Courier New',monospace;
}
*{box-sizing:border-box;margin:0;padding:0}
body{background:var(--bg);color:var(--text);font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;font-size:14px}
header{background:var(--surf);border-bottom:1px solid var(--border);padding:12px 16px;display:flex;align-items:center;position:sticky;top:0;z-index:50}
header h1{font-size:16px;font-weight:700;flex:1}
.hv{font-size:11px;color:var(--sub)}
nav{background:var(--surf);border-bottom:1px solid var(--border);display:flex;overflow-x:auto;scrollbar-width:none;position:sticky;top:45px;z-index:40}
nav::-webkit-scrollbar{display:none}
.tab{flex-shrink:0;padding:10px 14px;font-size:12px;font-weight:600;color:var(--sub);cursor:pointer;border-bottom:2px solid transparent;transition:.2s;white-space:nowrap}
.tab:hover{color:var(--text)}
.tab.active{color:var(--accent);border-bottom-color:var(--accent)}
main{max-width:560px;margin:0 auto;padding:14px 14px 60px}
.card{background:var(--surf);border:1px solid var(--border);border-radius:var(--r);padding:14px;margin-bottom:10px}
.card-title{font-weight:600;font-size:11px;color:var(--sub);text-transform:uppercase;letter-spacing:.05em;margin-bottom:10px}
.row{display:flex;align-items:center;gap:8px;margin-bottom:8px}
.lbl{font-size:13px;color:var(--sub);flex:0 0 130px}
select,input[type=text],input[type=password],input[type=number]{
width:100%;background:var(--surf2);border:1px solid var(--border);
border-radius:var(--r);color:var(--text);padding:8px 10px;font-size:13px;outline:none;transition:border .2s}
select:focus,input:focus{border-color:var(--accent)}
.sl-wrap{margin-bottom:12px}
.sl-head{display:flex;justify-content:space-between;font-size:12px;color:var(--sub);margin-bottom:5px}
input[type=range]{width:100%;-webkit-appearance:none;height:4px;border-radius:2px;background:var(--surf2);outline:none}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:18px;height:18px;border-radius:50%;background:var(--accent);cursor:pointer}
input[type=range]::-moz-range-thumb{width:18px;height:18px;border-radius:50%;background:var(--accent);cursor:pointer;border:none}
.btn{display:inline-flex;align-items:center;justify-content:center;padding:9px 16px;border-radius:var(--r);font-size:13px;font-weight:600;cursor:pointer;border:none;transition:.15s;width:100%;margin-top:6px}
.btn-p{background:var(--accent);color:#fff}.btn-p:hover{opacity:.85}
.btn-g{background:var(--green);color:#fff}.btn-g:hover{opacity:.85}
.btn-r{background:var(--red);color:#fff}.btn-r:hover{opacity:.85}
.btn-s{background:var(--surf2);color:var(--text);border:1px solid var(--border)}.btn-s:hover{border-color:var(--accent);color:var(--accent)}
.g2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.amp{width:12px;height:12px;border-radius:50%;background:var(--sub);display:inline-block;flex:none}
.amp.g{background:var(--green)}.amp.y{background:var(--yellow)}.amp.r{background:var(--red)}
.fstat{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:6px}
.fstat div{background:var(--surf2);border:1px solid var(--border);border-radius:6px;padding:6px 8px}
.fstat b{display:block;font-family:var(--mono);font-size:15px}
.fstat span{font-size:11px;color:var(--sub)}
.peer{border:1px solid var(--border);border-radius:6px;padding:8px;margin-bottom:6px;background:var(--surf2);font-size:12px}
.badge{display:inline-block;padding:2px 8px;border-radius:20px;font-size:11px;font-weight:600}
.bg-g{background:#1a3a1a;color:var(--green)}
.bg-r{background:#3a1a1a;color:var(--red)}
.bg-s{background:var(--surf2);color:var(--sub)}
.stabs{display:flex;gap:4px;flex-wrap:wrap;margin-bottom:12px}
.stab{padding:5px 10px;border-radius:var(--r);font-size:12px;font-weight:600;cursor:pointer;background:var(--surf2);color:var(--sub);border:1px solid var(--border);transition:.15s}
.stab.active{background:var(--accent);color:#fff;border-color:var(--accent)}
.mbar{height:8px;border-radius:4px;background:var(--surf2);border:1px solid var(--border);overflow:hidden;margin:2px 0 10px}
.mbar>div{height:100%;background:var(--accent)}
.cell-grid{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-top:8px}
.cell-box{background:var(--surf2);border-radius:var(--r);padding:8px;text-align:center}
.cell-v{font-size:17px;font-weight:700}
.cell-l{font-size:10px;color:var(--sub);margin-top:2px}
.dbg-grid{display:grid;grid-template-columns:repeat(2,1fr);gap:4px}
.dbg-item{background:var(--surf2);border-radius:4px;padding:6px 8px}
.dbg-k{font-size:10px;color:var(--sub)}
.dbg-v{font-size:13px;font-weight:600;margin-top:1px}
hr{border:none;border-top:1px solid var(--border);margin:10px 0}
.mono{font-family:var(--mono);font-size:12px}
.hidden{display:none!important}
/* v0.12: Tab "Speicher" (Sound-Zuordnung) */
.st-bar{height:8px;background:var(--surf2);border-radius:4px;overflow:hidden}
.st-bar i{display:block;height:100%;background:var(--accent);width:0}
.st-grp{font-size:11px;color:var(--sub);margin:10px 0 2px;text-transform:uppercase;letter-spacing:.05em}
.st-slot{display:grid;grid-template-columns:78px minmax(0,1fr) 36px;gap:6px;align-items:center;padding:3px 0}
.st-slot label{font-size:12px;color:var(--sub)}
.st-slot select{width:100%;min-width:0}
.st-ib{background:var(--surf2);border:1px solid var(--border);color:var(--text);border-radius:var(--r);height:34px;cursor:pointer}
.st-ib:hover{border-color:var(--accent);color:var(--accent)}
.st-file{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:2px 8px;padding:8px 0;border-top:1px solid var(--border)}
.st-file:first-child{border-top:0}
.st-fn{font-family:var(--mono);font-size:12.5px;overflow-wrap:anywhere}
.st-sz{color:var(--sub);font-size:11px}
.st-use{font-size:11px;color:var(--sub)}
.st-use.free{color:var(--yellow)}
.st-del{grid-row:span 2;align-self:center;background:none;border:1px solid var(--border);color:var(--red);border-radius:var(--r);padding:4px 10px;font-size:12px;cursor:pointer}
.st-del.ask{background:var(--red);border-color:var(--red);color:#fff}
.st-del.lock{color:var(--sub)}
.st-del.lock:hover{border-color:var(--yellow);color:var(--yellow)}
.st-lockbox{grid-column:1/-1;margin-top:6px;border:1px solid var(--yellow);border-radius:var(--r);padding:10px;font-size:12px;line-height:1.5}
.st-lockbox .st-lb-btns{display:flex;gap:6px;flex-wrap:wrap;margin-top:8px}
.st-lockbox button{width:auto;margin:0;padding:6px 12px;font-size:12px}
.st-miss{border:1px solid var(--red);border-radius:var(--r);padding:8px 10px;font-size:12px;line-height:1.5;margin-bottom:8px;color:var(--text)}
select.miss{border-color:var(--red)}
.st-up-warn{color:var(--yellow)}
/* Toast */
#toast{position:fixed;bottom:24px;left:50%;transform:translateX(-50%);
background:var(--green);color:#fff;padding:10px 20px;border-radius:var(--r);
font-size:13px;font-weight:600;opacity:0;transition:opacity .3s;pointer-events:none;z-index:99}
#toast.err{background:var(--red)}
#toast.show{opacity:1}
</style>
</head>
<body>
<header>
<h1>&#9654; Sound Mini</h1>
<span class="hv" id="hv">laden...</span>
</header>
<nav>
<div class="tab active" onclick="showTab('motor')">Motor</div>
<div class="tab" onclick="showTab('sounds')">Sounds</div>
<div class="tab" onclick="showTab('store')">Speicher</div>
<div class="tab" onclick="showTab('settings')">Einstellung</div>
<div class="tab" id="tab-btn-funk" style="display:none" onclick="showTab('funk')">Funk</div>
<div class="tab" onclick="showTab('wifi')">WiFi</div>
<div class="tab" onclick="showTab('lipo')">LiPo</div>
<div class="tab" onclick="showTab('debug')">Debug</div>
</nav>
<div id="toast"></div>
<main>

<div id="tab-motor">
<div class="card">
<div class="card-title">Motor Mode</div>
<select id="m-mode">
<option value="0">Eine Richtung</option>
<option value="1">Zwei Richtungen</option>
</select>
</div>
<div class="card">
<div class="card-title">Motor EIN Modus</div>
<select id="m-toggle">
<option value="0">Normal</option>
<option value="1">Toggle</option>
</select>
</div>
<div class="card">
<div class="card-title">Quelle Einschalten Motor</div>
<select id="m-src"></select>
</div>
<div class="card">
<div class="card-title">Quelle Motorspeed</div>
<select id="m-spd"></select>
</div>
<div class="card">
<div class="card-title">Lautst&auml;rke &amp; Drehzahl</div>
<div class="sl-wrap">
<div class="sl-head"><span>Volumen</span><span id="lv-m-vol">-</span></div>
<input type="range" id="m-vol" min="0" max="200" step="5" oninput="slUpd('m-vol','lv-m-vol')">
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Drehzahl min %</span><span id="lv-m-rmin">-</span></div>
<input type="range" id="m-rmin" min="0" max="200" step="5" oninput="slUpd('m-rmin','lv-m-rmin')">
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Drehzahl max %</span><span id="lv-m-rmax">-</span></div>
<input type="range" id="m-rmax" min="100" max="600" step="5" oninput="slUpd('m-rmax','lv-m-rmax')">
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Standgas Verz&ouml;gerung s</span><span id="lv-m-sdly">-</span></div>
<input type="range" id="m-sdly" min="0" max="60" step="2" oninput="slUpd('m-sdly','lv-m-sdly')">
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Motor Rampe %/s</span><span id="lv-m-ramp">-</span></div>
<input type="range" id="m-ramp" min="0" max="50" step="2" oninput="slUpd('m-ramp','lv-m-ramp')">
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Standgas Totband %</span><span id="lv-m-dead">-</span></div>
<input type="range" id="m-dead" min="0" max="50" step="2" oninput="slUpd('m-dead','lv-m-dead')">
</div>
</div>
<div class="g2">
<button class="btn btn-p" onclick="saveMotor()">Speichern</button>
<button class="btn btn-s" onclick="loadConfig()">Zur&uuml;cksetzen</button>
</div>
<div class="card" style="margin-top:10px">
<div class="card-title">Motor-Sound-Dateien verwalten</div>
<div style="font-size:12px;color:var(--sub);margin-bottom:10px">
Loop-, Standgas- und Start-Sound direkt per WLAN in den Sound-Speicher hochladen
oder von dort l&ouml;schen - wirkt sofort, ohne Neustart des Moduls. Die Datei
beh&auml;lt ihren Namen; tauschen geht auch im Tab Speicher.
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Loop</span></div>
<div style="font-size:12px;color:var(--sub);margin-bottom:6px" id="mf-loop-status">-</div>
<div class="g2">
<button class="btn btn-s" onclick="document.getElementById('mf-loop-file').click()">&#8679; Hochladen</button>
<button class="btn btn-r" onclick="deleteMotorFile('loop')">L&ouml;schen</button>
</div>
<input type="file" id="mf-loop-file" accept="audio/wav,.wav" style="display:none" onchange="uploadMotorFile('loop',this.files[0])">
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Standgas</span></div>
<div style="font-size:12px;color:var(--sub);margin-bottom:6px" id="mf-shut-status">-</div>
<div class="g2">
<button class="btn btn-s" onclick="document.getElementById('mf-shut-file').click()">&#8679; Hochladen</button>
<button class="btn btn-r" onclick="deleteMotorFile('shut')">L&ouml;schen</button>
</div>
<input type="file" id="mf-shut-file" accept="audio/wav,.wav" style="display:none" onchange="uploadMotorFile('shut',this.files[0])">
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Start</span></div>
<div style="font-size:12px;color:var(--sub);margin-bottom:6px" id="mf-start-status">-</div>
<div class="g2">
<button class="btn btn-s" onclick="document.getElementById('mf-start-file').click()">&#8679; Hochladen</button>
<button class="btn btn-r" onclick="deleteMotorFile('start')">L&ouml;schen</button>
</div>
<input type="file" id="mf-start-file" accept="audio/wav,.wav" style="display:none" onchange="uploadMotorFile('start',this.files[0])">
</div>
<div class="row hidden" id="mf-upload-progress">
<div style="font-size:12px;color:var(--sub)" id="mf-upload-status">-</div>
</div>
</div>
</div>

<div id="tab-sounds" class="hidden">
<div class="stabs" id="stabs"></div>
<div class="card">
<div class="card-title">Quelle Einschalten</div>
<select id="s-src"></select>
</div>
<div class="card">
<div class="card-title">Lautst&auml;rke</div>
<div class="sl-wrap">
<div class="sl-head"><span>Volumen</span><span id="lv-s-vol">-</span></div>
<input type="range" id="s-vol" min="0" max="200" step="5" oninput="slUpd('s-vol','lv-s-vol')">
</div>
</div>
<div class="card">
<div class="card-title">Wiedergabe Modus</div>
<select id="s-mode">
<option value="0">Normal</option>
<option value="1">Loop</option>
<option value="2">Tippbetrieb</option>
</select>
</div>
<div class="g2">
<button class="btn btn-p" onclick="saveSound()">Speichern</button>
<button class="btn btn-g" onclick="testSound()">&#9654; Test Sound</button>
</div>
<div class="card">
<div class="card-title">Sound-Datei (WAV) verwalten</div>
<div style="font-size:12px;color:var(--sub);margin-bottom:6px">
Sound <span id="snd-upload-label">-</span> (<code id="snd-file-name">-</code>)
</div>
<div style="font-size:12px;color:var(--sub);margin-bottom:10px" id="snd-file-status">-</div>
<div class="g2">
<button class="btn btn-s" onclick="document.getElementById('snd-upload-file').click()">&#8679; WAV hochladen</button>
<button class="btn btn-r" onclick="deleteSoundSlotFile()">L&ouml;schen</button>
</div>
<input type="file" id="snd-upload-file" accept="audio/wav,.wav" style="display:none" onchange="uploadSoundFile(this.files[0])">
<div class="row hidden" id="snd-upload-progress" style="margin-top:8px">
<div style="font-size:12px;color:var(--sub)" id="snd-upload-status">-</div>
</div>
<div style="font-size:12px;color:var(--sub);margin-top:10px">
Hochladen speichert die Datei mit ihrem Namen und legt sie auf diesen Sound.
L&ouml;schen entfernt die Datei aus dem Sound-Speicher (Flash). Andere Sounds
w&auml;hlst du im Tab Speicher. WAV, unkomprimiert, 8 oder 16 Bit, mono oder stereo, bis 48 kHz (wird vor dem Hochladen gepr&uuml;ft); wirkt sofort, ohne Neustart.
</div>
</div>
</div>

<div id="tab-store" class="hidden">
<div class="card">
<div class="card-title" id="st-title">Speicher</div>
<div class="st-bar"><i id="st-bar"></i></div>
<div style="font-size:12px;color:var(--sub);margin-top:6px" id="st-txt">-</div>
</div>
<div class="card">
<div class="card-title">Zuordnung</div>
<div style="font-size:12px;color:var(--sub);margin-bottom:4px">
Welcher gespeicherte Sound auf welchem Platz spielt. Ein Sound darf auf mehreren Pl&auml;tzen liegen.
&Auml;nderungen wirken sofort.
</div>
<div id="st-slots"></div>
</div>
<div class="card">
<div class="card-title">Gespeicherte Sounds</div>
<div id="st-files"></div>
<button class="btn btn-s" onclick="document.getElementById('st-up-file').click()">&#8679; WAV hochladen (Name bleibt erhalten)</button>
<input type="file" id="st-up-file" accept="audio/wav,.wav" multiple style="display:none" onchange="libUpload(this.files)">
<div class="row hidden" id="st-up-progress" style="margin-top:8px">
<div style="font-size:12px;color:var(--sub)" id="st-up-status">-</div>
</div>
<div style="font-size:12px;color:var(--sub);margin-top:8px" id="st-rule"></div>
</div>
</div>

<div id="tab-settings" class="hidden">
<div class="card" id="c-madr">
<div class="card-title">Modul Adresse (CRSF)</div>
<select id="mod-adr"></select>
</div>
<div class="card" id="c-mkan">
<div class="card-title">Mehrfachadress-Erweiterung (MKan)</div>
<div class="row" style="margin-bottom:10px">
<span class="lbl">Gruppe 1 (MKan 01-08)</span>
<select id="mkan-adr0"></select>
</div>
<div class="row">
<span class="lbl">Gruppe 2 (MKan 09-16)</span>
<select id="mkan-adr1"></select>
</div>
</div>
<hr>
<div class="card" id="c-storage">
<div class="card-title">Sound-Speicher (Flash)</div>
<div style="font-size:12px;color:var(--sub)" id="storage-info">-</div>
<div style="font-size:12px;color:var(--sub);margin-top:8px">
Sounds und Konfigurations-Backups liegen im Flash des Moduls.
</div>
</div>
<hr>
<div class="card" id="c-funk">
<div class="card-title">Funk (ESP-NOW)</div>
<div class="row" style="margin-bottom:10px">
<span class="lbl">Betrieb</span>
<select id="fk-mode" onchange="onFunkMode()">
<option value="0">Kabel (ohne Funk)</option>
<option value="1">Kabel + Funk (Zentrale)</option>
<option value="2">Funk (Teilnehmer)</option>
<option value="3">Funk (WM-Master, ESP-NOW v5/v6)</option>
</select>
</div>
<div id="fk-rows">
<div class="row" id="fk-row-phrase" style="display:none"><span class="lbl">ELRS-Bindephrase</span><input type="text" id="fk-phrase" maxlength="100" placeholder="wie beim Empf&auml;nger" autocomplete="off" style="flex:1;min-width:140px"><button class="btn btn-s" onclick="saveFunkPhrase()">&Uuml;bernehmen</button><button class="btn btn-s" id="fk-phrase-del" onclick="delFunkPhrase()">L&ouml;schen</button></div>
<div class="row" id="fk-row-uid" style="display:none"><span class="lbl">Bindungs-UID</span><span style="font-family:var(--mono)" id="fk-uid">-</span></div>
<div class="row" id="fk-row-id"><span class="lbl">Fahrzeug-Kennung</span><input type="number" id="fk-id" min="1" max="255" style="width:90px"></div>
<div class="row"><span class="lbl" id="fk-lbl-ch">Funkkanal</span><select id="fk-ch"></select></div>
<div class="row"><span class="lbl">Sendeleistung</span><select id="fk-pwr">
<option value="2">2 dBm</option><option value="5">5 dBm</option><option value="8">8 dBm</option>
<option value="11">11 dBm</option><option value="15">15 dBm</option><option value="20">20 dBm</option></select></div>
<div class="row" id="fk-row-rate"><span class="lbl">Kan&auml;le alle</span><select id="fk-rate">
<option value="0">jedes Frame</option><option value="5">5 ms</option><option value="10">10 ms</option>
<option value="20">20 ms</option><option value="50">50 ms</option></select></div>
<div class="row" id="fk-row-back"><span class="lbl">R&uuml;ckkanal</span><select id="fk-back">
<option value="1">An (Lua, Telemetrie)</option><option value="0">Aus (nur empfangen)</option></select></div>
</div>
<div style="font-size:12px;color:var(--sub);margin-top:6px" id="fk-help"></div>
<button class="btn btn-p" onclick="saveFunk()">Funk speichern</button>
<div style="font-size:12px;margin-top:6px" id="fk-hint"></div>
</div>
<hr>
<div class="card" id="c-portbc">
<div class="card-title">Port B / Port C</div>
<div class="row" style="margin-bottom:10px">
<span class="lbl">Port B Rolle</span>
<select id="portb-mode" onchange="onPortBMode()"></select>
</div>
<div class="row" id="row-portb-baud" style="margin-bottom:10px">
<span class="lbl">Port B Baudrate</span>
<select id="portb-baud"></select>
</div>
<div class="row" style="margin-bottom:10px">
<span class="lbl">Port C Rolle</span>
<select id="portc-mode" onchange="onPortCMode()"></select>
</div>
<div class="row" id="row-portc-baud" style="margin-bottom:10px">
<span class="lbl">Port C Baudrate</span>
<select id="portc-baud"></select>
</div>
<div id="portc-dup" style="color:var(--red);font-size:12px;margin-top:8px;display:none">
&#9888; Port C hatte dieselbe Rolle wie Port B und ist deshalb aus. S.Port, GPS und Raw laufen nur auf einem Port (CRSF darf auf beiden).
</div>
<div id="leak-rows" style="display:none;margin-top:8px"></div><!-- v0.21: Leckagesensor, Zeilen aus rc_common.js (rcLeakRows) -->
<div id="leak-rows2" style="display:none;margin-top:8px"></div><!-- v0.34: zweiter Leckagesensor an Port C -->
<div style="color:var(--yellow);font-size:12px;margin-top:8px" id="portbc-restart">
&#9888; Aenderungen an Port B/C wirken erst nach einem Neustart des Moduls. <a href="#" onclick="rcRestart('portbc-restart');return false">Jetzt neu starten</a>
</div>
</div>
<button class="btn btn-p" onclick="saveSettings()">Speichern</button>

<div class="card" id="c-cfgbackup" style="margin-top:10px">
<div class="card-title">Konfiguration sichern / wiederherstellen</div>
<div style="font-size:12px;color:var(--sub);margin-bottom:10px">
Export speichert die komplette Konfiguration (alle Sounds, Motor,
RC-System, Port B/C, WLAN, ...) als JSON-Datei auf diesem Geraet.
Import spielt eine zuvor exportierte Datei wieder ein.
</div>
<div class="g2">
<button class="btn btn-s" onclick="exportConfig()">&#8681; Export</button>
<button class="btn btn-s" onclick="document.getElementById('cfg-import-file').click()">&#8679; Import</button>
</div>
<input type="file" id="cfg-import-file" accept="application/json,.json" style="display:none" onchange="importConfigFile(this.files[0])">
<div style="color:var(--yellow);font-size:12px;margin-top:8px">
&#9888; Import ueberschreibt die aktuelle Konfiguration vollstaendig
(inkl. WLAN-Zugangsdaten). Aenderungen an Port B/C/Hardware wirken wie
ueblich erst nach einem Neustart des Moduls.
</div>
<div style="font-size:12px;color:var(--sub);margin-top:14px;margin-bottom:10px">
Zusaetzlich im Flash des Moduls, unabhaengig vom Browser. Es bleiben
die letzten 5 eigenen Sicherungen und 3 automatische (vor jedem
Import und Firmware-Update).
</div>
<div class="g2">
<button class="btn btn-s" onclick="flashBackupSave()">&#128190; Im Modul sichern</button>
<button class="btn btn-s" onclick="flashBackupList()">&#8679; Aus Modul laden</button>
</div>
<div class="hidden" id="fb-list" style="margin-top:8px">
<select id="fb-select" style="width:100%;margin-bottom:6px"></select>
<div class="g2">
<button class="btn btn-s" onclick="flashBackupRestore()">Wiederherstellen</button>
<button class="btn btn-r" onclick="flashBackupDelete()">L&ouml;schen</button>
</div>
</div>
<div style="color:var(--yellow);font-size:12px;margin-top:8px">
&#9888; Das Backup uebersteht Flashen und OTA, nicht aber &quot;Erase
Flash&quot;, ein anderes Partitionsschema oder <code>pio run -t uploadfs</code>
(schreibt den ganzen Flash-Speicher neu, auch die Backups). Vorher als
Datei exportieren.
</div>
</div>

<div class="card" style="margin-top:10px">
<div class="card-title">Neustart</div>
<button class="btn btn-s" onclick="rcRestart('restart-msg')">&#8635; Modul neu starten</button>
<div id="restart-msg" style="font-size:12px;margin-top:8px"></div>
<div style="font-size:12px;color:var(--sub);margin-top:8px">
Speichert offene Einstellungen, blendet laufende Sounds aus und startet das
Modul neu (auch im Lua-Menue: "Neustart"). Ein eingeschaltetes WLAN ist
danach sofort wieder an, die Seite laedt neu, sobald das Modul antwortet.
</div>
</div>
<div class="card" style="margin-top:10px">
<div class="card-title">Werkseinstellung</div>
<div id="rc-factory"></div>
</div>
<div class="card" id="c-ota" style="margin-top:10px">
<div class="card-title">Firmware-Update (OTA)</div>
<div style="font-size:12px;color:var(--sub);margin-bottom:10px">
Spielt eine mit der Arduino-IDE gebaute .bin-Datei direkt per WLAN auf das
Modul auf - Ausbauen und USB-Flashen ist damit nicht mehr noetig.
</div>
<button class="btn btn-s" onclick="document.getElementById('ota-file').click()">&#8679; Firmware-Datei waehlen (.bin)</button>
<input type="file" id="ota-file" accept=".bin,application/octet-stream" style="display:none" onchange="uploadOtaFile(this.files[0])">
<div class="row hidden" id="ota-progress" style="margin-top:8px">
<span class="lbl" id="ota-status"></span>
</div>
<div style="color:var(--yellow);font-size:12px;margin-top:8px">
&#9888; Waehrend des Uploads die Spannungsversorgung des Moduls NICHT
unterbrechen. Update moeglichst bei ueber ESC/Akku bestromtem Modul
durchfuehren, nicht nur ueber USB - manche USB-Anschluesse liefern
beim Flash-Schreiben nicht genug Strom, ein dadurch ausgeloester Reset
bricht den Upload ab. Nach erfolgreichem Upload startet das Modul
automatisch neu und die WLAN-Verbindung bricht dabei kurz ab - das ist
normal.
</div>
</div>
</div>

<div id="tab-funk" class="hidden">
<div class="card">
<div style="display:flex;align-items:center;gap:8px;flex-wrap:wrap">
<span class="amp" id="f-amp"></span><b id="f-name"></b>
<span class="badge" id="f-role"></span><span class="badge" id="f-state"></span>
</div>
<div style="font-size:11px;color:var(--sub);margin-top:6px;font-family:var(--mono)" id="f-sub"></div>
<div id="f-warn" style="display:none;margin-top:8px;color:var(--yellow);font-size:12px"></div>
</div>
<div class="card"><div class="card-title">Dieses Modul, pro Sekunde</div><div class="fstat" id="f-own"></div></div>
<div class="card">
<div class="card-title" id="f-peers-title">Gegenstellen</div>
<div id="f-peers"></div>
<button class="btn btn-s" onclick="xpost('/api/funk/reset',{},loadFunk)">Z&auml;hler zur&uuml;cksetzen</button>
<div style="font-size:12px;color:var(--sub);margin-top:8px">Ampel: gr&uuml;n = Verlust unter 1 % und RSSI &uuml;ber &minus;75 dBm, gelb = bis 5 % oder bis &minus;85 dBm, rot = schlechter.</div>
</div>
</div>

<div id="tab-wifi" class="hidden">
<div class="card">
<div class="card-title">WiFi Einstellungen</div>
<div class="sl-wrap">
<div class="sl-head"><span>SSID</span></div>
<input type="text" id="w-ssid" maxlength="31">
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Passwort</span></div>
<input type="password" id="w-pass" maxlength="63">
</div>
<div class="sl-wrap">
<div class="sl-head"><span>AP IP-Adresse</span></div>
<input type="text" id="w-ip" maxlength="15" placeholder="192.168.1.1">
<div style="font-size:11px;color:var(--sub);margin-top:3px">(Neue IP gilt nach Neustart)</div>
</div>
<div class="sl-wrap">
<div class="sl-head"><span>Ger&auml;tename (TBS Agent)</span></div>
<input type="text" id="w-dev" maxlength="23">
<div style="font-size:11px;color:var(--sub);margin-top:3px">(Im Agent sichtbar als Name@Adresse)</div>
</div>
<button class="btn btn-p" onclick="saveWifi()">Speichern</button>
</div>

<div class="card" id="c-wifi-always" style="margin-top:10px">
<div class="card-title">WLAN dauerhaft aktiv (empfohlen)</div>
<div class="row" style="margin-bottom:10px">
<span class="lbl">Beim Start an, bleibt dauerhaft an</span>
<input type="checkbox" id="w-always-on" onchange="onWifiAlwaysOnChange()">
</div>
<button class="btn btn-p" onclick="saveWifi()">Speichern</button>
<div style="font-size:12px;color:var(--sub);margin-top:8px">
Modul ist nach jedem Einschalten sofort per WLAN erreichbar, ohne
BOOT-Taste oder manuellen Schalter. Ist diese Option aus, geht das WLAN
an, wenn du nach dem Einschalten innerhalb von 3 s die BOOT-Taste kurz
drueckst (die LED blinkt dabei blau), ueber "WLAN jetzt" (auch im
Lua-Menue) oder automatisch bei Signalverlust. Ist diese Option aktiv,
wirkt "WLAN automatisch bei Signalverlust" weiter unten nicht mehr
(dort ausgegraut). Eine Aenderung hier wird zwar
sofort gespeichert, wirkt sich aber wie die anderen Einstellungen auf
dieser Seite erst ab dem naechsten Neustart des Moduls aus - das WLAN
bleibt also bis dahin im aktuellen Zustand.
</div>
</div>

<div class="card" id="c-wifi-now" style="margin-top:10px">
<div class="card-title">WLAN jetzt</div>
<div class="row" style="margin-bottom:10px">
<span class="lbl">Status</span>
<span id="wifi-status-now">-</span>
</div>
<button class="btn btn-s" id="wifi-toggle-btn" onclick="toggleWifiNow()">...</button>
<div style="font-size:12px;color:var(--sub);margin-top:8px">
Schaltet den WLAN-Access-Point sofort ein oder aus - wirkt nur fuer die
aktuelle Laufzeit, ohne Einfluss auf das Verhalten beim naechsten
Einschalten des Moduls.
</div>
</div>

<div class="card" id="c-wifi-auto" style="margin-top:10px">
<div class="card-title">WLAN automatisch bei Signalverlust</div>
<div id="wifi-auto-overridden-hint" class="hidden" style="font-size:12px;color:var(--yellow);margin-bottom:8px">
Wirkungslos, solange "WLAN dauerhaft aktiv" oben eingeschaltet ist.
</div>
<div class="row" style="margin-bottom:10px">
<span class="lbl">Aktivieren</span>
<input type="checkbox" id="w-auto-enable">
</div>
<div class="row">
<span class="lbl">Timeout ohne RC-Signal (s)</span>
<input type="number" id="w-auto-timeout" min="5" max="240" style="width:100px">
</div>
<button class="btn btn-p" style="margin-top:10px" onclick="saveWifi()">Speichern</button>
<div style="font-size:12px;color:var(--sub);margin-top:8px">
Schaltet das WLAN automatisch ein, wenn ueber die eingestellte Zeit kein
gueltiges CRSF-Signal anliegt. Bleibt danach an, bis es
manuell ausgeschaltet wird oder das Modul neu startet - kein
"Flackern", wenn das Signal zwischenzeitlich zurueckkehrt.
</div>
</div>
</div>

<div id="tab-lipo" class="hidden">
<div class="card">
<div class="card-title">Sensor Adresse (Poll-ID)</div>
<div class="row" style="margin-bottom:4px">
<span class="lbl">Sensor 1 (Pack 1)</span>
<select id="pid0" style="width:auto"></select>
</div>
<div style="font-size:11px;color:var(--sub);margin-bottom:10px">Werkseinstellung: ID 2 (A1), so kommt der FLVSS ab Werk</div>
<div class="row" style="margin-bottom:4px">
<span class="lbl">Sensor 2 (Pack 2)</span>
<select id="pid1" style="width:auto"></select>
</div>
<div style="font-size:11px;color:var(--sub);margin-bottom:10px">Werkseinstellung: ID 3 (22). Zweiten Sensor am selben Kabel auf diese ID umstellen</div>
<div class="row" style="margin-bottom:4px">
<span class="lbl">LiPo Quelle</span>
<select id="psrc" style="width:auto"></select>
</div>
<div style="font-size:11px;color:var(--sub);margin-bottom:10px">Nummer der Zellspannungen von Pack 1 im Sender, die weiteren Packs zählen hoch. Haben mehrere Module LiPo-Sensoren, jedem Modul eine eigene Quelle geben. Wirkt sofort.</div>
<button class="btn btn-p" onclick="saveLipo()">Speichern</button>
</div>
<div class="card">
<div style="display:flex;align-items:center;justify-content:space-between;margin-bottom:10px">
<span class="card-title" style="margin:0">Live Sensorwerte</span>
<button class="btn btn-s" style="width:auto;padding:4px 12px;margin:0;font-size:11px" onclick="loadDebug()">&#8635; Aktualisieren</button>
</div>
<div id="lipo-packs"><div style="color:var(--sub);font-size:12px">Wird geladen...</div></div>
</div>
</div>

<div id="tab-debug" class="hidden">
<div class="card">
<div style="display:flex;align-items:center;justify-content:space-between;margin-bottom:10px">
<span class="card-title" style="margin:0">BUS Kan&auml;le</span>
<button class="btn btn-s" style="width:auto;padding:4px 12px;margin:0;font-size:11px" onclick="loadDebug()">&#8635; Aktualisieren</button>
</div>
<div class="dbg-grid" id="dbg-ch"></div>
</div>
<div class="card">
<div class="card-title">Speicherbelegung</div>
<div id="dbg-mem"></div>
</div>
<div class="card">
<div class="card-title">WAV Dateien</div>
<div id="dbg-wav"></div>
</div>
<div class="card">
<div class="card-title">Dateien im Flash</div>
<div id="dbg-fsfiles"></div>
</div>
<div class="card">
<div class="card-title">GPS</div>
<div id="dbg-gps"></div>
</div>
<div class="card">
<div class="card-title">S.Port Diagnose</div>
<div id="dbg-sport-diag"></div>
</div>
<div class="card">
<div class="card-title">CRSF Diagnose</div>
<div id="dbg-crsf-diag"></div>
</div>
<div class="card">
<div class="card-title">Konfiguration</div>
<div id="dbg-cfg" class="mono" style="line-height:1.9;color:var(--sub)"></div>
</div>
</div>

</main>
<script src="/rc_common.js"></script>
<script>
rcFactoryCard(document.getElementById('rc-factory'),{btn:'btn btn-r',btn2:'btn btn-s',
items:['Sound-Zuordnung, Lautstärke, Wiedergabe','Motor-Einstellungen','Adresse, Gruppen','Port B/C, LiPo-Sensoren','WLAN-Name, Passwort, Gerätename','Funk-Kopplung, LED-Farbfolge'],
keep:'Sound-Dateien im Flash (außer mit Haken unten), Flash-Backups'});
</script>
<script>
var cfg={}, dbg={}, curSnd=1, lipoTmr=0;
var TABS=['motor','sounds','store','settings','funk','wifi','lipo','debug'];   // v0.14: Funk

var toastTmr=0;
function errText(c){
var m={
sd_locked:'Datei ist schreibgeschuetzt oder gesperrt',
sd_write :'Schreiben fehlgeschlagen (Speicher voll, schreibgeschuetzt oder defekt)',
sd_busy  :'Speicher gerade belegt - bitte erneut versuchen',
bad_name :'Ungueltiger Dateiname',
aborted  :'Uebertragung abgebrochen',
in_use   :'Datei liegt noch auf einem Platz',
wav_short:'Datei zu kurz fuer eine WAV-Datei',
wav_mp3  :'Das ist eine MP3-Datei mit .wav-Endung. Bitte als WAV speichern',
wav_riff :'Keine WAV-Datei (Kennung RIFF fehlt)',
wav_wave :'Keine WAV-Datei (Kennung WAVE fehlt)',
wav_nofmt:'WAV-Datei ist beschaedigt (Teil fmt fehlt)',
wav_format:'Komprimiertes Format wird nicht unterstuetzt, nur unkomprimiertes PCM',
wav_bits :'Nur 8 oder 16 Bit werden unterstuetzt',
wav_channels:'Nur mono oder stereo wird unterstuetzt',
wav_rate :'Samplerate zu hoch (hoechstens 48000 Hz)'
};
return m[c] ? m[c] : c;
}
function toast(msg,err){
var el=document.getElementById('toast');
el.textContent=msg; el.className=err?'err show':'show';
clearTimeout(toastTmr);
toastTmr=setTimeout(function(){el.className=err?'err':'';},2200);
}

function showTab(t){
TABS.forEach(function(n){
var el=document.getElementById('tab-'+n);
if(el) el.className=(n===t?'':'hidden');
});
document.querySelectorAll('.tab').forEach(function(el,i){
el.className='tab'+(TABS[i]===t?' active':'');
});
if(t==='debug'||t==='lipo'||t==='wifi') loadDebug();
clearInterval(lipoTmr); lipoTmr=0;
if(t==='lipo'||t==='debug'||t==='wifi') lipoTmr=setInterval(loadDebug,2000);
if(t==='motor'||t==='sounds') loadSoundFileStatus();
if(t==='store') loadSoundLib();   // v0.12: Sound-Zuordnung
clearInterval(funkTmr); funkTmr=0;
if(t==='funk'){ loadFunk(); funkTmr=setInterval(loadFunk,1000); }   // v0.14
}

function xget(url,_,cb){
var x=new XMLHttpRequest();
x.open('GET',url,true);
x.onload=function(){if(cb)cb(x.responseText);};
x.send();
}
function xpost(url,data,cb){
var x=new XMLHttpRequest();
x.open('POST',url,true);
x.setRequestHeader('Content-Type','application/json');
x.onload=function(){if(cb)cb(x.responseText);};
x.onerror=function(){toast('Verbindungsfehler',1);};
x.send(JSON.stringify(data));
}

var G_BUS_LOW ={l:'BUS Kanal Low', o:function(){var a=[];for(var i=0;i<16;i++)a.push([i,'BUS Kanal Low '+(i<9?'0':'')+(i+1)]);return a;}()};
var G_BUS_HIGH={l:'BUS Kanal High',o:function(){var a=[];for(var i=0;i<16;i++)a.push([20+i,'BUS Kanal High '+(i<9?'0':'')+(i+1)]);return a;}()};
var G_EK      ={l:'Einkanal',      o:function(){var a=[];for(var i=0;i<8;i++)a.push([70+i,'Einkanal '+(i<9?'0':'')+(i+1)]);return a;}()};
var G_MKAN    ={l:'Mehrfachkanal (MKan)', o:function(){var a=[];for(var i=0;i<16;i++)a.push([80+i,'MKan '+(i<9?'0':'')+(i+1)]);return a;}()};
var G_OPT     ={l:'Optionen',      o:[[200,'Dauerbetrieb an'],[999,'Deaktiviert']]};
var G_OPT_D   ={l:'Optionen',      o:[[999,'Deaktiviert']]};
var G_BUS_SPD ={l:'BUS Kanal',     o:function(){var a=[];for(var i=0;i<16;i++)a.push([i,'BUS Kanal '+(i<9?'0':'')+(i+1)]);return a;}()};

function srcGroups() {
return [G_BUS_LOW, G_BUS_HIGH, G_EK, G_MKAN, G_OPT];
}
function spdGroups() {
return [G_BUS_SPD, G_OPT_D];
}

function fillSel(id,groups){
var sel=document.getElementById(id); if(!sel)return;
sel.innerHTML='';
groups.forEach(function(g){
var og=document.createElement('optgroup'); og.label=g.l;
g.o.forEach(function(o){
var opt=document.createElement('option');
opt.value=o[0]; opt.textContent=o[1]; og.appendChild(opt);
});
sel.appendChild(og);
});
}
function fillSelFlat(id,namesStr){
var sel=document.getElementById(id); if(!sel)return;
sel.innerHTML='';
if(!namesStr)return;
namesStr.split(';').forEach(function(name,i){
var opt=document.createElement('option');
opt.value=i; opt.textContent=name; sel.appendChild(opt);
});
}
function fillModAdr(){
var sel=document.getElementById('mod-adr'); sel.innerHTML='';
for(var i=0;i<=20;i++){var o=document.createElement('option');o.value=i;o.textContent=i;sel.appendChild(o);}
}
function fillGroupAdr(id){
var sel=document.getElementById(id); sel.innerHTML='';
for(var i=0;i<=20;i++){var o=document.createElement('option');o.value=i;o.textContent=i;sel.appendChild(o);}
var od=document.createElement('option');od.value=255;od.textContent='Deaktiviert';sel.appendChild(od);
}

function sv(id,v){var el=document.getElementById(id);if(el)el.value=v;}
function gv(id){var el=document.getElementById(id);return el?el.value:'';}
function gi(id){return parseInt(gv(id))||0;}
function slUpd(sid,lid){var v=gv(sid);document.getElementById(lid).textContent=v;}
function slSet(sid,lid,v){sv(sid,v);if(lid)document.getElementById(lid).textContent=v;}

var PORTB_BAUD_DEFAULTS = {};
function onPortBMode(){
var m = gi('portb-mode');
if (PORTB_BAUD_DEFAULTS[m] !== undefined && PORTB_BAUD_DEFAULTS[m] !== 0 && m !== 4) rcFillBaud(document.getElementById('portb-baud'), PORTB_BAUD_DEFAULTS[m]);
var row = document.getElementById('row-portb-baud');
if (row) row.className = 'row'+(m===0?' hidden':'');
showLeakRows();
}
// v0.21: Leckagesensor (RC_Common rcLeak*), Zeilen nur bei Rolle Leck, wirkt sofort
function showLeakRows(){
var el=document.getElementById('leak-rows'); if(!el)return;
var pc=document.getElementById('portc-mode');
var lb=gi('portb-mode')===5,lc=!!(pc&&pc.parentNode.style.display!=='none'&&gi('portc-mode')===5);   // v0.34: je Port ein Fuehler
el.style.display=lb?'':'none';
var el2=document.getElementById('leak-rows2'); if(!el2)return;
el2.style.display=lc?'':'none';
var h=el2.querySelector('div[style]'); if(h) h.style.display=lb?'none':'';
}
function leakPost(o){
xpost('/api/config',o,function(r){
try{var p=JSON.parse(r);if(p.ok){toast((o.leak_test||o.leak2_test)?'Test-Alarm 10 s':'Leckagesensor gespeichert');return;}}catch(e){}
toast('Fehler',1);
});
}
function onPortCMode(){
var m = gi('portc-mode');
if (PORTB_BAUD_DEFAULTS[m] !== undefined && PORTB_BAUD_DEFAULTS[m] !== 0 && m !== 4) rcFillBaud(document.getElementById('portc-baud'), PORTB_BAUD_DEFAULTS[m]);
var row = document.getElementById('row-portc-baud');
if (row) row.className = 'row'+(m===0?' hidden':'');
showLeakRows();
}

function buildSndTabs(){
var c=document.getElementById('stabs'); c.innerHTML='';
for(var i=1;i<=4;i++){
var b=document.createElement('div');
b.className='stab'+(i===1?' active':'');
b.textContent='Sound '+i; b.setAttribute('data-s',i);
b.onclick=(function(n){return function(){selSnd(n);};})(i);
c.appendChild(b);
}
}
function selSnd(n){
curSnd=n;
document.querySelectorAll('.stab').forEach(function(el){
el.className='stab'+(parseInt(el.getAttribute('data-s'))===n?' active':'');
});
var lbl=document.getElementById('snd-upload-label'); if(lbl) lbl.textContent=n;
document.getElementById('snd-upload-progress').className='row hidden';
updateSoundFileStatusDisplay();
if(!cfg.sounds)return;
var s=cfg.sounds[n-1];
sv('s-src',s.source); slSet('s-vol','lv-s-vol',s.vol); sv('s-mode',s.mode);
}

var funkTmr=0, funkModeCfg=0;
function funkAmp(loss,rssi,ok){ if(!ok)return 'r'; if(loss<1&&rssi>-75)return 'g'; if(loss<=5&&rssi>=-85)return 'y'; return 'r'; }
function fmtLoss(v){return v.toFixed(1).replace('.',',')+' %';}
function fillFunk(f){
var s=document.getElementById('fk-ch');
if(!s.options.length) for(var c=1;c<=13;c++) s.add(new Option('Kanal '+c+([1,6,11].indexOf(c)>=0?' (empfohlen)':''),c));
sv('fk-mode',f.mode);
funkModeCfg=f.mode;
sv('fk-id',f.id); sv('fk-ch',f.ch); sv('fk-pwr',f.pwr); sv('fk-rate',f.rate); sv('fk-back',f.back?1:0);
document.getElementById('fk-uid').textContent=f.uid||(f.mode===3?'keine (WM-Master braucht sie)':'keine (Kennung gilt)');
document.getElementById('tab-btn-funk').style.display=f.boot?'':'none';
onFunkMode();
}
function onFunkMode(){
var m=gi('fk-mode');
document.getElementById('fk-rows').style.display=m?'':'none';
document.getElementById('fk-row-rate').style.display=m===1?'':'none';
document.getElementById('fk-row-back').style.display=(m===2||m===3)?'':'none';
document.getElementById('fk-row-id').style.display=m===3?'none':'';
document.getElementById('fk-row-phrase').style.display=m?'':'none';   // v0.31: auch Zentrale/Teilnehmer (optional)
document.getElementById('fk-row-uid').style.display=m?'':'none';
document.getElementById('fk-phrase-del').style.display=m===3?'none':'';
document.getElementById('fk-lbl-ch').textContent=m===3?'Startkanal (Suche)':'Funkkanal';
document.getElementById('fk-help').textContent=m===1
?'Zentrale: Kanaele kommen vom Empfaenger am Kabel und gehen zusaetzlich in den Funk. Pro Fahrzeug genau eine Zentrale.'
:m===3?'WM-Master: Der ELRS-Empfaenger mit Wilhelm Meiers ESP-NOW-Master (ELRS-Fork, Protokoll v5/v6) schickt Kanaele und Lua direkt per Funk. Bindephrase wie beim Empfaenger eintragen. Den Kanal sucht das Modul selbst (Vorgabe beim Master: Kanal 1). Bis zu 4 Module je Master, der Kabel-Eingang (Port A) bleibt frei.'
:m===2?'Teilnehmer: Kanaele kommen aus dem Funk, der Kabel-Eingang (Port A) bleibt frei. Kennung und Kanal wie bei der Zentrale einstellen.'
:'Ohne Funk: Kanaele nur vom Kabel (Port A).';
if(m===1||m===2) document.getElementById('fk-help').textContent+=' Optional: Mit Bindephrase (z. B. dieselbe wie bei ELRS) zaehlt statt der Kennung die UID daraus; dann bei allen Teilen dieselbe Phrase eintragen, auch am CRSF-Link. Diese Phrase ist getrennt von der WM-Master-Phrase.';
}
function delFunkPhrase(){   // v0.31: Bindephrase entfernen, dann gilt wieder die Kennung
xpost('/api/config',{funk_phrase_clear:1},function(){
var h=document.getElementById('fk-hint');
h.innerHTML='Bindephrase geloescht, es gilt wieder die Kennung (nach einem Neustart). <a href="#" onclick="rcRestart(\'fk-hint\');return false">Jetzt neu starten</a>'; h.style.color='var(--green)';
loadConfig();
});
}
function saveFunkPhrase(){   // WM-Master: UID rechnet das Modul (MD5 wie ELRS), die Phrase wird nicht gespeichert
var ph=document.getElementById('fk-phrase').value;
if(!ph.trim()){alert('Bitte die Bindephrase eintragen.');return;}
xpost('/api/config',{funk_phrase:ph},function(){
document.getElementById('fk-phrase').value='';
var h=document.getElementById('fk-hint');
h.innerHTML='Bindephrase uebernommen, wirkt nach einem Neustart des Moduls. <a href="#" onclick="rcRestart(\'fk-hint\');return false">Jetzt neu starten</a>'; h.style.color='var(--green)';
loadConfig();
});
}
function saveFunk(){
var id=Math.max(1,Math.min(255,gi('fk-id')||1));
var d={funk_mode:gi('fk-mode'),funk_id:id,funk_ch:gi('fk-ch'),funk_pwr:gi('fk-pwr'),funk_rate:gi('fk-rate'),funk_back:gi('fk-back')};
xpost('/api/config',d,function(){
var h=document.getElementById('fk-hint');
h.innerHTML='Gespeichert, wirkt nach einem Neustart des Moduls. <a href="#" onclick="rcRestart(\'fk-hint\');return false">Jetzt neu starten</a>'; h.style.color='var(--green)';
loadConfig();
});
}
function loadFunk(){
xget('/api/funk',0,function(r){
var f; try{f=JSON.parse(r);}catch(e){return;}
if(!f||!f.role)return;
var ok=f.connected, Z=(f.role==='Zentrale');
document.getElementById('f-amp').className='amp '+funkAmp(f.loss,f.rssi,ok);
document.getElementById('f-name').textContent=f.name+' @'+f.addr_nr;
document.getElementById('f-role').textContent=f.role;
var st=document.getElementById('f-state');
st.textContent=ok?'Funk-Verbindung da':'keine Funk-Verbindung';
st.style.background=ok?'#12341f':'#3b1414'; st.style.color=ok?'var(--green)':'var(--red)';
document.getElementById('f-sub').textContent='Kennung '+f.id+' · Kanal '+f.ch+' · '+f.pwr+' dBm · CRSF-Adresse '+f.addr+' · MAC '+f.mac;
var w=[];
if(f.conflict) w.push('Funk-Konflikt: eine zweite Zentrale mit derselben Kennung ist im Funk. Pro Fahrzeug nur eine Zentrale.');
if(f.dup_addr) w.push('Adresskonflikt: eine Gegenstelle hat dieselbe CRSF-Adresse ('+f.addr+'). Modul-Adresse aendern.');
if(f.wm){   // WM-Master
if(!f.wm.uid) w.push('Keine Bindephrase eingestellt: Reiter Einstellungen, Karte Funk.');
else if(!f.wm.found) w.push('Suche den WM-Master (UID '+f.wm.uid+'), gerade Kanal '+f.ch+(f.wm.scan?'':' (keine Suche, solange das WLAN an ist: Startkanal muss zum Master passen)')+'.');
else if(f.wm.slot<0) w.push('Master gefunden, Anmeldung laeuft ('+f.wm.joins+' Anmeldungen gesendet, '+f.wm.missed+' Sendefenster verpasst, RSSI '+f.rssi+' dBm).');
else if(!f.wm.valid) w.push('Master meldet: ELRS-Link weg. Failsafe.');
}
if(!ok&&!Z) w.push('Failsafe: seit '+(f.lost_ms/1000).toFixed(1).replace('.',',')+' s nichts von der Zentrale. Motor und Sounds aus, an Port B/C geht nichts weiter.');
var wd=document.getElementById('f-warn'); wd.style.display=w.length?'':'none'; wd.innerHTML=w.join('<br>');
var o=f.own;
var t=Z?[[o.ch_cable,'Kanaele vom Kabel'],[o.frames_out,'Frames in den Funk'],[o.frames_in,'Antworten aus Funk'],[o.sent,'Pakete gesendet'],[o.noack,'nicht zugestellt'],[o.qfull,'Warteschlange voll']]
:[[o.ch_funk,'Kanaele aus Funk'],[o.frames_in,'Frames aus Funk'],[o.frames_out,'Antworten in den Funk'],[o.sent,'Pakete gesendet'],[o.noack,'nicht zugestellt'],[o.qfull,'Warteschlange voll']];
document.getElementById('f-own').innerHTML=t.map(function(x){return '<div><b>'+x[0]+'</b><span>'+x[1]+'</span></div>';}).join('');
document.getElementById('f-peers-title').textContent='Gegenstellen ('+f.peers.length+')';
document.getElementById('f-peers').innerHTML=f.peers.length?f.peers.map(function(p){
return '<div class="peer"><div style="display:flex;gap:8px;align-items:center;flex-wrap:wrap"><span class="amp '+funkAmp(p.loss,p.rssi,p.alive)+'"></span><b>'+p.name+'</b><span class="badge">'+p.role+'</span><span style="font-family:var(--mono);color:var(--sub)">'+p.addr+'</span></div>'+
'<div style="color:var(--sub);margin-top:4px">RSSI '+p.rssi+' dBm · Verlust '+fmtLoss(p.loss)+' · Pakete/s '+p.pps+'</div></div>';
}).join(''):'<div style="font-size:12px;color:var(--sub)">Noch keine Gegenstelle gehoert.</div>';
});
}

function loadConfig(){
xget('/api/config',0,function(resp){
try{cfg=JSON.parse(resp);}catch(e){toast('Ladefehler',1);return;}
document.getElementById('hv').textContent='v'+cfg.version;
var m=cfg.motor;
sv('m-mode',m.mode); sv('m-toggle',m.toggle);
sv('m-src',m.source); sv('m-spd',m.speed_src);
slSet('m-vol','lv-m-vol',m.vol);
slSet('m-rmin','lv-m-rmin',m.rpm_min);
slSet('m-rmax','lv-m-rmax',m.rpm_max);
slSet('m-sdly','lv-m-sdly',m.shutdown_s);
slSet('m-ramp','lv-m-ramp',m.ramp);
slSet('m-dead','lv-m-dead',m.deadband);
if(cfg.sounds) selSnd(curSnd);
var s=cfg.settings;
sv('mod-adr',s.modul_adr);
sv('mkan-adr0',s.mkan_adr0); sv('mkan-adr1',s.mkan_adr1);
fillSelFlat('portb-mode', s.portb_options);
fillSelFlat('portc-mode', s.portb_options);
PORTB_BAUD_DEFAULTS = s.portb_baud_defaults || {};
sv('portb-mode', s.portb_role); rcFillBaud(document.getElementById('portb-baud'), s.portb_baud);
sv('portc-mode', s.portc_role); rcFillBaud(document.getElementById('portc-baud'), s.portc_baud);
var rb=document.getElementById('row-portb-baud'); if(rb) rb.className='row'+(s.portb_role===0?' hidden':'');
var rc=document.getElementById('row-portc-baud'); if(rc) rc.className='row'+(s.portc_role===0?' hidden':'');
var pd=document.getElementById('portc-dup'); if(pd) pd.style.display=s.portc_dup?'block':'none';
if(s.portc_present===0){ ['portc-mode','portc-baud'].forEach(function(id){var e=document.getElementById(id); if(e&&e.parentNode) e.parentNode.style.display='none';}); if(pd) pd.style.display='none'; }
var lk=document.getElementById('leak-rows');   // v0.21: Leckagesensor
var lk2=document.getElementById('leak-rows2');   // v0.34: Port C
if(lk&&!lk._leak){ rcLeakRows(lk,{lbl:'lbl',btn:'btn btn-s',title:'Leck Port B',post:leakPost}); rcLeakPoll(lk,'/api/debug',function(d){return d.leak;}); }
if(lk2&&!lk2._leak){ rcLeakRows(lk2,{lbl:'lbl',btn:'btn btn-s',title:'Leck Port C',pre:'leak2_',post:leakPost}); rcLeakPoll(lk2,'/api/debug',function(d){return d.leak2;}); }
rcLeakFill(lk,s); rcLeakFill(lk2,s); showLeakRows();
var si=document.getElementById('storage-info');
if(si){
var mb=function(b){return (b/1048576).toFixed(2)+' MB';};
si.textContent='Aktiv: '+s.storage_active+(s.storage_ready?'':' (nicht verfuegbar!)')+
(s.storage_ready?', frei '+mb(s.storage_total-s.storage_used)+' von '+mb(s.storage_total):'');
}
onPortBMode();
if(cfg.funk) fillFunk(cfg.funk);   // v0.14
var w=cfg.wifi;
sv('w-ssid',w.ssid); sv('w-pass',w.pass||'');
sv('w-ip',w.ip); sv('w-dev',w.device);
var wao=document.getElementById('w-always-on');
if(wao) wao.checked = (w.always_on===undefined) ? true : !!w.always_on;
var wae=document.getElementById('w-auto-enable');
if(wae) wae.checked = !!w.auto_enable;
sv('w-auto-timeout', w.auto_timeout);
onWifiAlwaysOnChange();
var sp=cfg.sport;
fillPid('pid0',sp.poll_id0); fillPid('pid1',sp.poll_id1);
rcFillSelect(document.getElementById('psrc'),RC_SPORT_SRC,sp.sport_src||0);
});
}

function loadDebug(){
xget('/api/debug',0,function(resp){
try{dbg=JSON.parse(resp);}catch(e){return;}
renderDbg(); renderLipo(); renderWifiLiveStatus();
});
}
function renderDbg(){
var ch=document.getElementById('dbg-ch');
if(ch&&dbg.channels){
ch.innerHTML='';
dbg.channels.forEach(function(v,i){
ch.innerHTML+='<div class="dbg-item"><div class="dbg-k">K'+(i+1)+'</div><div class="dbg-v">'+v+'</div></div>';
});
}
var me=document.getElementById('dbg-mem');
if(me&&dbg.mem){
var m=dbg.mem, mb=function(b){return (b/1048576).toFixed(2)+' MB';},
kb=function(b){return Math.round(b/1024)+' KB';};
var bar=function(lbl,used,size,txt){
var p=size?Math.round(used*100/size):0;
var c=p>=98?'var(--red)':(p>=90?'var(--yellow)':'var(--accent)');
return '<div class="row" style="margin-bottom:0"><span class="lbl">'+lbl+'</span><span style="font-family:var(--mono);font-size:12px">'+txt+' ('+p+' %)</span></div>'+
'<div class="mbar"><div style="width:'+p+'%;background:'+c+'"></div></div>';
};
var h=bar('Firmware',m.app_used,m.app_size,mb(m.app_used)+' von '+mb(m.app_size));
h+=m.fs_size?bar('Sounds (Flash)',m.fs_used,m.fs_size,mb(m.fs_used)+' von '+mb(m.fs_size)+', frei '+mb(m.fs_size>m.fs_used?m.fs_size-m.fs_used:0))
:'<div class="row"><span class="lbl">Sounds (Flash)</span><span class="badge bg-r">nicht verf&uuml;gbar</span></div>';
h+=bar('RAM',m.heap_size-m.heap_free,m.heap_size,'belegt '+kb(m.heap_size-m.heap_free)+' von '+kb(m.heap_size)+', frei '+kb(m.heap_free)+', min frei '+kb(m.heap_min));
h+=m.psram_size?bar('PSRAM',m.psram_size-m.psram_free,m.psram_size,'belegt '+mb(m.psram_size-m.psram_free)+' von '+mb(m.psram_size)+', frei '+mb(m.psram_free))
:'<div class="row"><span class="lbl">PSRAM</span><span class="badge bg-s">nicht erkannt</span></div>';
h+='<div style="font-size:11px;color:var(--sub)">Firmware: Platz in der App-Partition (OTA). Sounds: Flash-Dateisystem mit Sounds und Backups. Prozent = belegter Anteil. RAM: min frei = kleinster freier Wert seit dem Start.</div>';
me.innerHTML=h;
}
var wv=document.getElementById('dbg-wav');
if(wv&&dbg.wav){
var h='';
dbg.wav.forEach(function(f){
h+='<div class="row"><span class="lbl">'+f.n+'</span><span class="badge '+(f.e?'bg-g':'bg-r')+'">'+(f.e?Math.round(f.s/1024)+' KB':'fehlt')+'</span></div>';
});
wv.innerHTML=h;
}
var ff=document.getElementById('dbg-fsfiles');
if(ff&&dbg.fsfiles){
var h='',sum=0;
dbg.fsfiles.forEach(function(f){
sum+=f.s;
h+='<div class="row"><span class="lbl" style="font-family:var(--mono);font-size:12px">'+f.n+'</span><span style="font-family:var(--mono);font-size:12px">'+Math.round(f.s/1024)+' KB</span></div>';
});
if(!dbg.fsfiles.length) h='<div style="font-size:12px;color:var(--sub)">keine Dateien</div>';
else h+='<div class="row"><span class="lbl">Summe</span><span style="font-family:var(--mono);font-size:12px">'+(sum/1048576).toFixed(2)+' MB</span></div>';
h+='<div style="font-size:11px;color:var(--sub)">Sounds (Flash) oben = diese Dateien auf 4-KB-Bl&ouml;cke aufgerundet plus Verwaltung, deshalb etwas mehr als die Summe.</div>';
ff.innerHTML=h;
}
var gp=document.getElementById('dbg-gps');
if(gp&&dbg.gps){
var g=dbg.gps,sb=dbg.sport&&dbg.sport.bus;
if(sb&&(sb.gps||sb.sats!==undefined)){gp.innerHTML='<div class="row"><span class="lbl">Quelle</span><span class="badge bg-g">S.Port-GPS</span></div>'+
'<div class="row"><span class="lbl">Fix</span><span class="badge '+(sb.gps?'bg-g':'bg-r')+'">'+(sb.gps?'OK':'kein Fix')+'</span></div>'+
(sb.sats!==undefined?'<div class="row"><span class="lbl">Satelliten</span><span style="font-family:var(--mono)">'+sb.sats+'</span></div>':'')+
(sb.gps&&sb.gps.kmh!==undefined?'<div class="row"><span class="lbl">Geschwindigkeit</span><span style="font-family:var(--mono)">'+sb.gps.kmh+' km/h</span></div>':'')+
(g.active?'<div style="font-size:11px;color:var(--sub);margin-top:8px">NMEA-GPS ist aktiv, gesendet wird aber das S.Port-GPS (Vorrang).</div>':'');}
else if(!g.active){gp.innerHTML='<div class="row"><span class="lbl">Status</span><span class="badge bg-r">Kein Port auf GPS</span></div>';}
else{gp.innerHTML='<div class="row"><span class="lbl">Baudrate</span><span style="font-family:var(--mono)">'+(g.auto?'Auto ':'')+(g.locked?g.baud:'sucht …')+'</span></div>'+
'<div class="row"><span class="lbl">Fix</span><span class="badge '+(g.fix?'bg-g':'bg-r')+'">'+(g.fix?'OK':'kein Fix')+'</span></div>'+
'<div class="row"><span class="lbl">Satelliten</span><span style="font-family:var(--mono)">'+g.sats+'</span></div>'+
'<div class="row"><span class="lbl">Geschwindigkeit</span><span style="font-family:var(--mono)">'+g.speed+' km/h</span></div>';}
}
var sd=document.getElementById('dbg-sport-diag');
if(sd&&dbg.sport){
var s=dbg.sport;
var h='<div class="row"><span class="lbl">Rohbytes empfangen</span><span style="font-family:var(--mono)">'+s.raw_bytes+'</span></div>'+
'<div class="row"><span class="lbl">Polls gesendet</span><span style="font-family:var(--mono)">'+s.polls_sent+'</span></div>'+
'<div class="row"><span class="lbl">G&uuml;ltige Frames</span><span style="font-family:var(--mono)">'+s.valid_frames+'</span></div>'+
'<div class="row"><span class="lbl">Keine/ung&uuml;ltige Antwort</span><span style="font-family:var(--mono)">'+s.no_response+'</span></div>'+
'<div class="row"><span class="lbl">CRC-Fehler</span><span style="font-family:var(--mono)">'+s.crc_errors+'</span></div>'+
'<div class="row"><span class="lbl">Letzte Poll-ID (Echo)</span><span style="font-family:var(--mono)">'+s.last_poll_id+'</span></div>';
var hint='';
if(s.raw_bytes==0) hint='Es kommen ueberhaupt keine Bytes an - Verkabelung/Diode/Baudrate (57600, invertiert) pruefen.';
else if(s.valid_frames==0 && s.no_response>0) hint='Polls werden gesendet, aber es kommt nie ein gueltiges DATA_FRAME zurueck - passt die eingestellte Sensor-ID (Reiter LiPo) zu den tatsaechlich angeschlossenen FLVSS/MLVSS-Sensoren?';
else if(s.crc_errors>s.valid_frames) hint='Viele CRC-Fehler im Verhaeltnis zu gueltigen Frames - deutet auf Stoerungen oder eine wacklige Verbindung hin.';
if(hint) h+='<div style="font-size:11px;color:var(--sub);margin-top:8px">'+hint+'</div>';
if(s.bus){
var L=rcSportBusRows(s.bus);
h+='<div style="margin-top:10px;font-weight:600">Telemetrie aus dem S.Port</div>';
if(!L.length)h+='<div style="font-size:12px;color:var(--sub)">Au&szlig;er LiPo-Zellen keine Werte erkannt.</div>';
L.forEach(function(r){h+='<div class="row"><span class="lbl">'+r[0]+'</span><span style="font-family:var(--mono)">'+r[1]+'</span></div>';});
}
if(s.scan){
h+='<div style="margin-top:10px;font-weight:600">Bus-Scan (alle 28 IDs, '+s.scan.polls+' Abfragen)</div>';
var R=rcSportScanRows(s.scan);
if(!R.length)h+='<div style="font-size:12px;color:var(--sub)">Noch keine Antwort. Ein Durchlauf dauert etwa 2,5 s.</div>';
R.forEach(function(r){h+='<div class="row"><span class="lbl">'+r[0]+'</span><span>'+r[1]+'</span></div>';});
}
sd.innerHTML=h;
}
var cd=document.getElementById('dbg-crsf-diag');
if(cd&&dbg.crsf_diag){
var c=dbg.crsf_diag;
var h2='<div class="row"><span class="lbl">Rohbytes empfangen</span><span style="font-family:var(--mono)">'+c.raw_bytes+'</span></div>'+
'<div class="row"><span class="lbl">G&uuml;ltige Frames</span><span style="font-family:var(--mono)">'+c.valid_frames+'</span></div>'+
'<div class="row"><span class="lbl">CRC-Fehler</span><span style="font-family:var(--mono)">'+c.crc_errors+'</span></div>'+
'<div class="row"><span class="lbl">Device-Pings erhalten</span><span style="font-family:var(--mono)">'+c.device_pings+'</span></div>'+
'<div class="row"><span class="lbl">Parameter-Reads erhalten</span><span style="font-family:var(--mono)">'+c.param_reads+'</span></div>'+
'<div class="row"><span class="lbl">Parameter-Writes erhalten</span><span style="font-family:var(--mono)">'+c.param_writes+'</span></div>';
var hint2='';
if(c.raw_bytes==0) hint2='Es kommen ueberhaupt keine Bytes an - TX/RX vertauscht oder Baudrate falsch?';
else if(c.device_pings==0) hint2='Es kommen Bytes/Frames an, aber noch kein Device-Ping vom Sender - "Sensoren entdecken"/Geraeteliste am Sender einmal ausloesen.';
if(hint2) h2+='<div style="font-size:11px;color:var(--sub);margin-top:8px">'+hint2+'</div>';
cd.innerHTML=h2;
}
var dc=document.getElementById('dbg-cfg');
if(dc&&cfg.motor&&cfg.settings){
var m=cfg.motor,s=cfg.settings;
dc.innerHTML=
'Modul-Adr:'+s.modul_adr+' MKan:'+s.mkan_adr0+'/'+s.mkan_adr1+'<br>'+
'Motor-Start:'+m.source+' Speed:'+m.speed_src+'<br>'+
'Rampe:'+m.ramp+' Totband:'+m.deadband+'<br>'+
'S.Port:0x'+(cfg.sport?cfg.sport.poll_id0:'?')+'/0x'+(cfg.sport?cfg.sport.poll_id1:'?');
}
}
function renderLipo(){
var el=document.getElementById('lipo-packs');
if(!el)return;
if(!dbg.sport){el.innerHTML='<div style="color:var(--sub);font-size:12px">Keine Daten empfangen</div>';return;}
if(dbg.sport_active!==undefined&&!dbg.sport_active){
el.innerHTML='<div style="color:var(--yellow);font-size:12px">&#9888; Kein Port steht auf S.Port &ndash; LiPo-Telemetrie inaktiv.<br>Unter Einstellungen &rarr; Port B oder Port C auf "S.Port" stellen und neu starten.</div>';
return;
}
var sp=dbg.sport,h='';
sp.packs.forEach(function(p,i){
h+='<div style="margin-bottom:14px">';
h+='<div class="row"><span style="font-weight:700">Pack '+(i+1)+(p.id?' (ID '+p.id+')':'')+'</span>';
h+='<span class="badge '+(p.online?'bg-g':'bg-s')+'">'+(p.online?'online':'offline')+'</span></div>';
if(p.online){
h+='<div class="row"><span class="lbl">Gesamt</span><span style="font-weight:700">'+p.total.toFixed(2)+' V</span></div>';
h+='<div class="row"><span class="lbl">SoC</span><span style="font-weight:700">'+sp.soc+' %</span></div>';
h+='<div class="row"><span class="lbl">Min-Zelle</span><span style="font-weight:700">'+p.min.toFixed(3)+' V</span></div>';
h+='<div class="cell-grid">';
for(var c=0;c<p.cells;c++){
var v=p.cv[c];
var col=v<3.5?'var(--red)':v<3.7?'var(--yellow)':'var(--green)';
h+='<div class="cell-box"><div class="cell-v" style="color:'+col+'">'+v.toFixed(3)+'</div><div class="cell-l">Z'+(c+1)+'</div></div>';
}
h+='</div>';
}else{
h+='<div style="color:var(--sub);font-size:12px;padding:6px 0">Kein Signal &ndash; Sensor angeschlossen und Poll-ID korrekt?</div>';
}
h+='</div>';
});
el.innerHTML=h||'<div style="color:var(--sub)">Keine Sensordaten</div>';
}

function saveMotor(){
var m={
source:gi('m-src'), speed_src:gi('m-spd'),
vol:gi('m-vol'), mode:gi('m-mode'), toggle:gi('m-toggle'),
rpm_min:gi('m-rmin'), rpm_max:gi('m-rmax'),
shutdown_s:gi('m-sdly'), ramp:gi('m-ramp'), deadband:gi('m-dead')
};
xpost('/api/sound',{
id:0, source:m.source, speed_src:m.speed_src,
vol:m.vol, motor_mode:m.mode, toggle:m.toggle,
rpm_min:m.rpm_min, rpm_max:m.rpm_max,
shutdown_s:m.shutdown_s, ramp:m.ramp, deadband:m.deadband
},function(r){
try{var d=JSON.parse(r);if(d.ok){
if(cfg.motor) cfg.motor=Object.assign(cfg.motor,m);
xget('/save',0,function(){toast('Motor gespeichert');});return;}}catch(e){}
toast('Fehler',1);
});
}
function saveSound(){
var newSrc=gi('s-src'), newVol=gi('s-vol'), newMode=gi('s-mode');
xpost('/api/sound',{
id:curSnd,
source:newSrc, vol:newVol, mode:newMode
},function(r){
try{var d=JSON.parse(r);if(d.ok){
if(cfg.sounds&&cfg.sounds[curSnd-1]){
cfg.sounds[curSnd-1].source=newSrc;
cfg.sounds[curSnd-1].vol=newVol;
cfg.sounds[curSnd-1].mode=newMode;
}
xget('/save',0,function(){toast('Sound '+curSnd+' gespeichert');});return;}}catch(e){}
toast('Fehler',1);
});
}
function testSound(){
xpost('/api/sound',{id:curSnd,test:true},function(){toast('Sound '+curSnd+' wird gespielt');});
}
var sndSlots={}, sndLib=null, sndMaxLen=26, delAsk='';
function curSlotKey(){ return String(curSnd); }
function sanName(n){
var b=String(n).split(/[\\\/]/).pop().replace(/\.wav$/i,'');
b=b.replace(/ä/g,'ae').replace(/ö/g,'oe').replace(/ü/g,'ue')
.replace(/Ä/g,'Ae').replace(/Ö/g,'Oe').replace(/Ü/g,'Ue').replace(/ß/g,'ss')
.replace(/\s+/g,'_').replace(/[^A-Za-z0-9_\-]/g,'');
if(!b) b='sound';
return b.substr(0,sndMaxLen)+'.wav';
}
function bareName(n){ return String(n).replace(/\.wav$/i,''); }
function escH(s){ return String(s).replace(/[&<>"]/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c];}); }
function fmtKB(b){ return Math.max(1,Math.round(b/1024))+' KB'; }
function loadSoundFileStatus(){
xget('/api/soundfiles',0,function(r){
try{ var d=JSON.parse(r); if(d&&d.ok&&d.slots){ sndSlots=d.slots; updateSoundFileStatusDisplay(); } }
catch(e){}
});
}
function fmtSlotStatus(k){
var f=sndSlots[k];
if(!f) return '-';
if(!f.file) return 'Kein Sound zugeordnet';
return f.exists ? (f.file+' ('+fmtKB(f.size)+')') : (f.file+' fehlt im Sound-Speicher');
}
function updateSoundFileStatusDisplay(){
var k=curSlotKey(), f=sndSlots[k];
var nm=document.getElementById('snd-file-name'); if(nm) nm.textContent=(f&&f.file)?f.file:'leer';
var st=document.getElementById('snd-file-status'); if(st) st.textContent=fmtSlotStatus(k);
['loop','shut','start'].forEach(function(m){
var el=document.getElementById('mf-'+m+'-status');
if(el) el.textContent=fmtSlotStatus(m);
});
}
var WAV_TIP=' Tipp: mit dem Sound-Aufbereiter (Ordner werkzeuge im Repo) umwandeln.';
function checkWav(file,cb){
var r={err:[],warn:[]};
if(!/\.wav$/i.test(file.name)){ r.err.push('Nur .wav-Dateien erlaubt.'); cb(r); return; }
if(file.size<44){ r.err.push(errText('wav_short')+'.'); cb(r); return; }
if(sndLib&&sndLib.total){
var old=0; sndLib.files.forEach(function(f){ if(f.name.toLowerCase()===sanName(file.name).toLowerCase()) old=f.size; });
var fr=sndLib.total-sndLib.used+old;
if(file.size>fr){ r.err.push('Zu gross: '+(file.size/1048576).toFixed(2)+' MB, frei sind nur '+(Math.max(0,fr)/1048576).toFixed(2)+' MB. Kuerzer schneiden oder mit dem Sound-Aufbereiter verkleinern.'); cb(r); return; }
}
var rd=new FileReader();
rd.onerror=function(){ cb(r); };   // nicht lesbar: das Modul prueft selbst
rd.onload=function(){
var b=new Uint8Array(rd.result), n=b.length;
function tag(o,t){ return o+4<=n&&String.fromCharCode(b[o],b[o+1],b[o+2],b[o+3])===t; }
function u16(o){ return b[o]|(b[o+1]<<8); }
function u32(o){ return (b[o]|(b[o+1]<<8)|(b[o+2]<<16)|(b[o+3]<<24))>>>0; }
if(!tag(0,'RIFF')){
var mp3=(b[0]===73&&b[1]===68&&b[2]===51)||(b[0]===255&&(b[1]&224)===224);
r.err.push(errText(mp3?'wav_mp3':'wav_riff')+'.'+WAV_TIP); cb(r); return; }
if(!tag(8,'WAVE')){ r.err.push(errText('wav_wave')+'.'); cb(r); return; }
var o=12, fmt=null, dLen=-1, dOff=-1;
while(o+8<=n){
var len=u32(o+4);
if(tag(o,'fmt ')&&o+24<=n){ fmt={af:u16(o+8),ch:u16(o+10),sr:u32(o+12),bits:u16(o+22)};
if(fmt.af===0xFFFE&&len>=40&&o+34<=n) fmt.af=u16(o+32); }
if(tag(o,'data')){ dLen=len; dOff=o+8; break; }
o+=8+len+(len&1);
}
if(!fmt){ if(dOff>=0) r.err.push(errText('wav_nofmt')+'.'); cb(r); return; }
if(fmt.af!==1) r.err.push('Komprimiertes Format (Code '+fmt.af+') wird nicht unterstuetzt, nur unkomprimiertes PCM.'+WAV_TIP);
else if(fmt.bits!==8&&fmt.bits!==16) r.err.push(fmt.bits+' Bit wird nicht unterstuetzt, nur 8 oder 16 Bit.'+WAV_TIP);
else if(fmt.ch!==1&&fmt.ch!==2) r.err.push(fmt.ch+' Kanaele werden nicht unterstuetzt, nur mono oder stereo.'+WAV_TIP);
else if(fmt.sr>48000) r.err.push('Samplerate '+fmt.sr+' Hz ist zu hoch (hoechstens 48000 Hz).'+WAV_TIP);
if(r.err.length){ cb(r); return; }
if(fmt.ch===2) r.warn.push('Stereo belegt doppelt so viel Speicher wie mono');
if(fmt.sr>22050) r.warn.push(fmt.sr+' Hz belegt viel Speicher, 22050 Hz reichen meist');
if(fmt.bits===8) r.warn.push('8 Bit klingt rauschiger, 16 Bit wird empfohlen');
if(dOff>=0&&dOff+dLen>file.size+1) r.warn.push('Datei scheint abgeschnitten');
cb(r);
};
rd.readAsArrayBuffer(file.slice(0,4096));
}
function uploadWav(file,slot,statusEl,progEl,done){
if(!file) return;
checkWav(file,function(chk){
if(chk.err.length){
if(progEl) progEl.className='row';
if(statusEl) statusEl.textContent='Nicht hochgeladen: '+file.name+' - '+chk.err.join(' ');
toast('Upload abgelehnt: '+file.name,1);
if(done) done(false);
return;
}
uploadWavSend(file,slot,statusEl,progEl,done,chk.warn);
});
}
function uploadWavSend(file,slot,statusEl,progEl,done,warn){
var name=sanName(file.name);
if(progEl) progEl.className='row';
if(statusEl) statusEl.textContent='Hochladen '+name+' … (0%)';
var fd=new FormData();
fd.append('file',file,name);
var x=new XMLHttpRequest();
x.open('POST','/api/soundupload?name='+encodeURIComponent(name)+(slot?'&slot='+encodeURIComponent(slot):''),true);
x.upload.onprogress=function(e){
if(e.lengthComputable&&statusEl) statusEl.textContent='Hochladen '+name+' … ('+Math.round(e.loaded/e.total*100)+'%)';
};
x.onload=function(){
var d=null; try{ d=JSON.parse(x.responseText); }catch(e){}
if(d&&d.ok){
if(statusEl){
statusEl.textContent='Fertig: '+d.file+' ('+fmtKB(d.size)+')'+(warn&&warn.length?'. Hinweis: '+warn.join(', ')+'.':'');
statusEl.className=warn&&warn.length?'st-up-warn':'';
}
toast((name===file.name?(name+' gespeichert'):(file.name+' gespeichert als '+name))+(warn&&warn.length?' (mit Hinweis)':''));
} else {
if(statusEl){ statusEl.textContent='Fehler: '+errText(d?d.error:''); statusEl.className=''; }
toast('Upload fehlgeschlagen',1);
}
loadSoundFileStatus(); if(sndLib) loadSoundLib();
if(done) done(d&&d.ok);
};
x.onerror=function(){ if(statusEl) statusEl.textContent='Verbindungsfehler'; toast('Verbindungsfehler',1); if(done) done(false); };
x.send(fd);
}
function uploadSoundFile(file){
uploadWav(file,curSlotKey(),document.getElementById('snd-upload-status'),document.getElementById('snd-upload-progress'));
document.getElementById('snd-upload-file').value='';
}
function uploadMotorFile(slot,file){
uploadWav(file,slot,document.getElementById('mf-upload-status'),document.getElementById('mf-upload-progress'));
var inp=document.getElementById('mf-'+slot+'-file'); if(inp) inp.value='';
}
function deleteSlotFile(slot,label){
var f=sndSlots[slot];
if(!f||!f.file){ toast('Kein Sound zugeordnet',1); return; }
if(!confirm('Datei "'+f.file+'" aus dem Sound-Speicher loeschen? Alle Plaetze mit dieser Datei werden leer.')) return;
deleteWav(f.file,function(){ toast(label+': '+f.file+' geloescht'); },true);
}
function deleteSoundSlotFile(){ deleteSlotFile(curSlotKey(),'Sound '+curSnd); }
function deleteMotorFile(slot){ deleteSlotFile(slot,slot==='loop'?'Loop':slot==='shut'?'Standgas':'Start'); }
function deleteWav(name,ok,force){
xpost('/api/sounddelete?name='+encodeURIComponent(name)+(force?'&force=1':''),{},function(r){
var d=null; try{ d=JSON.parse(r); }catch(e){}
if(d&&d.ok){ if(ok) ok(); }
else toast('Loeschen fehlgeschlagen: '+errText(d?d.error:''),1);
loadSoundFileStatus(); if(sndLib) loadSoundLib();
});
}

function loadSoundLib(){
xget('/api/soundlib',0,function(r){
try{ var d=JSON.parse(r); if(d&&d.ok){ sndLib=d; if(d.maxlen) sndMaxLen=d.maxlen; renderSoundLib(); } }
catch(e){ toast('Ladefehler',1); }
});
}
function renderSoundLib(){
var d=sndLib; if(!d) return;
var used=+d.used||0, total=+d.total||0;
var bar=document.getElementById('st-bar'); if(bar) bar.style.width=(total?Math.min(100,used/total*100):0).toFixed(1)+'%';
var tx=document.getElementById('st-txt');
if(tx) tx.textContent=total ? (d.files.length+' Sounds, '+(used/1048576).toFixed(2)+' MB von '+(total/1048576).toFixed(2)+' MB belegt, '+((total-used)/1048576).toFixed(2)+' MB frei') : 'Sound-Speicher nicht verfuegbar';
var tt=document.getElementById('st-title'); if(tt) tt.textContent='Speicher ('+(d.store||'')+')';
var names=d.files.map(function(f){return f.name;});
var lnames=names.map(function(n){return n.toLowerCase();});
var h='', miss=[];
d.slots.forEach(function(s){ if(s.file&&lnames.indexOf(s.file.toLowerCase())<0) miss.push(s); });
if(miss.length) h+='<div class="st-miss">&#9888; '+miss.map(function(s){return '<b>'+escH(s.label)+'</b> zeigt auf '+escH(s.file);}).join(', ')+
'. Die Datei fehlt im Speicher, deshalb bleibt '+(miss.length>1?'es dort':'dieser Platz')+' still. Datei neu hochladen oder einen anderen Sound w&auml;hlen.</div>';
d.slots.forEach(function(s,i){
if(i===0) h+='<div class="st-grp">Motor</div>';
if(i===3) h+='<div class="st-grp">Sounds</div>';
var opts='<option value="">(leer)</option>';
var list=names.slice();
if(s.file && list.indexOf(s.file)<0) list.unshift(s.file);
list.forEach(function(n){
var miss=names.indexOf(n)<0;
opts+='<option value="'+escH(n)+'"'+(n===s.file?' selected':'')+'>'+escH(bareName(n))+(miss?' (fehlt)':'')+'</option>';
});
h+='<div class="st-slot"><label for="st-sel-'+s.key+'">'+escH(s.label)+'</label>'+
'<select id="st-sel-'+s.key+'"'+(s.file&&lnames.indexOf(s.file.toLowerCase())<0?' class="miss"':'')+' data-slot="'+s.key+'" onchange="setSlotFile(this)">'+opts+'</select>'+
(i<3?'<span></span>':'<button class="st-ib" title="Testen" onclick="testSlot(\''+s.key+'\')">&#9654;</button>')+'</div>';
});
document.getElementById('st-slots').innerHTML=h;
var fh='';
d.files.forEach(function(f,i){
var users=d.slots.filter(function(s){return s.file.toLowerCase()===f.name.toLowerCase();}).map(function(s){return s.label;});
var ask=(delAsk===f.name), lock=users.length>0;
fh+='<div class="st-file"><div class="st-fn">'+escH(f.name)+' <span class="st-sz">'+fmtKB(f.size)+'</span></div>'+
(lock?'<button class="st-del lock" onclick="libDelete('+i+')">&#128274; Belegt</button>'
:'<button class="st-del'+(ask?' ask':'')+'" onclick="libDelete('+i+')">'+(ask?'Wirklich?':'L&ouml;schen')+'</button>')+
'<div class="st-use'+(lock?'':' free')+'">'+(lock?'spielt auf: '+escH(users.join(', ')):'keinem Platz zugeordnet')+'</div>'+
(lock&&ask?'<div class="st-lockbox"><b>Wird noch verwendet von: '+escH(users.join(', '))+'.</b><br>Wenn du die Datei l&ouml;schst, '+
(users.length>1?'werden diese Pl&auml;tze':'wird dieser Platz')+' leer und spielt nichts mehr. Besser: erst oben unter &bdquo;Zuordnung&ldquo; einen anderen Sound w&auml;hlen.'+
'<div class="st-lb-btns"><button class="btn btn-r" onclick="libDelete('+i+',1)">Pl&auml;tze leeren und l&ouml;schen</button>'+
'<button class="btn btn-s" onclick="delAsk=\'\';renderSoundLib()">Abbrechen</button></div></div>':'')+
'</div>';
});
if(d.more) fh+='<div class="st-use">Weitere Dateien werden nicht angezeigt.</div>';
document.getElementById('st-files').innerHTML=fh||'<div class="st-use">Noch keine Sounds gespeichert.</div>';
var ru=document.getElementById('st-rule');
if(ru) ru.textContent='Der Name bleibt erhalten. Umlaute werden ersetzt (ä → ae), Leerzeichen werden zu _, höchstens '+sndMaxLen+' Zeichen plus .wav. Erlaubt: WAV, unkomprimiert, 8 oder 16 Bit, mono oder stereo, bis 48 kHz.';
}
function setSlotFile(sel){
var slot=sel.getAttribute('data-slot'), file=sel.value;
xpost('/api/soundmap',{slot:slot,file:file},function(r){
var d=null; try{ d=JSON.parse(r); }catch(e){}
if(d&&d.ok){
var s=sndLib.slots.filter(function(x){return x.key===slot;})[0];
if(s) s.file=file;
toast((file?bareName(file):'(leer)')+' → '+(s?s.label:slot));
renderSoundLib(); loadSoundFileStatus();
} else { toast('Zuordnung fehlgeschlagen',1); loadSoundLib(); }
});
}
function testSlot(slot){
xpost('/api/sound',{id:parseInt(slot),test:true},function(){ toast('Sound '+slot+' wird gespielt'); });
}
function libDelete(i,force){
var f=sndLib.files[i]; if(!f) return;
var lock=sndLib.slots.some(function(s){return s.file.toLowerCase()===f.name.toLowerCase();});
if(!force){
if(delAsk!==f.name){ delAsk=f.name; renderSoundLib(); return; }
if(lock){ delAsk=''; renderSoundLib(); return; }
}
delAsk='';
deleteWav(f.name,function(){ toast(f.name+' geloescht'+(lock?', Plaetze leer':'')); },!!force);
}
function libUpload(files){
var list=[].slice.call(files||[]);
var st=document.getElementById('st-up-status'), pr=document.getElementById('st-up-progress');
(function next(){
if(!list.length){ document.getElementById('st-up-file').value=''; return; }
uploadWav(list.shift(),'',st,pr,function(){ next(); });
})();
}
function saveSettings(){
var d={
modul_adr:gi('mod-adr'),
mkan_adr0:gi('mkan-adr0'), mkan_adr1:gi('mkan-adr1'),
portb_role:gi('portb-mode'), portb_baud:gi('portb-baud'),
portc_role:gi('portc-mode'), portc_baud:gi('portc-baud')
};
xpost('/api/config',d,function(r){
try{var p=JSON.parse(r);if(p.ok){
loadConfig();
toast('Einstellungen gespeichert');return;}}catch(e){}
toast('Fehler',1);
});
}

function exportConfig(){
xget('/api/config',0,function(resp){
var text=resp;
try{ text=JSON.stringify(JSON.parse(resp),null,2); }catch(e){ /* notfalls Rohtext exportieren */ }
var name='sound-mini-config';
var dev=gv('w-dev');
if(dev) name+='-'+dev.replace(/[^A-Za-z0-9_-]+/g,'_');
name+='.json';
var blob=new Blob([text],{type:'application/json'});
var url=URL.createObjectURL(blob);
var a=document.createElement('a');
a.href=url; a.download=name;
document.body.appendChild(a); a.click(); document.body.removeChild(a);
setTimeout(function(){URL.revokeObjectURL(url);},1000);
toast('Konfiguration exportiert');
});
}
function collectConfig(){
return new Promise(function(res){
var x=new XMLHttpRequest();
x.open('GET','/api/config',true);
x.onload=function(){ try{ res(JSON.parse(x.responseText)); }catch(e){ res(null); } };
x.onerror=function(){ res(null); };
x.send();
});
}

function importConfigFile(file){
if(!file) return;
var reader=new FileReader();
reader.onload=function(){
var data;
try{ data=JSON.parse(reader.result); }catch(e){ toast('Ungueltige JSON-Datei',1); return; }
if(!data||!data.settings||!data.motor||!data.sounds){
toast('Datei enthaelt keine gueltige Modul-Konfiguration',1); return;
}
if(!confirm('Aktuelle Konfiguration (inkl. WLAN-Zugangsdaten) durch die Datei ersetzen?')) return;
importConfigData(data);
};
reader.onerror=function(){ toast('Datei konnte nicht gelesen werden',1); };
reader.readAsText(file);
document.getElementById('cfg-import-file').value='';
}

function stripUndef(o){
Object.keys(o).forEach(function(k){ if(o[k]===undefined) delete o[k]; });
return o;
}
function runSteps(steps,done){
var i=0;
function nextStep(){
if(i>=steps.length){ done(); return; }
steps[i++](nextStep);
}
nextStep();
}

function importConfigData(data){
toast('Sichere bisherigen Stand...');
rcBackupSnapshot(collectConfig).then(function(){ importConfigRun(data); });
}
function importConfigRun(data){
var s=data.settings||{}, w=data.wifi||{}, sp=data.sport||{}, m=data.motor||{};

var settingsPost=stripUndef({
modul_adr:s.modul_adr,
mkan_adr0:s.mkan_adr0, mkan_adr1:s.mkan_adr1,
portb_role:s.portb_role, portb_mode:(s.portb_role===undefined?s.portb_mode:undefined),
portb_baud:s.portb_baud,
portc_role:s.portc_role, portc_mode:(s.portc_role===undefined?s.portc_mode:undefined),
portc_baud:s.portc_baud,
portc_gps:(s.portc_role===undefined&&s.portc_mode===undefined?s.portc_gps:undefined),
ssid:w.ssid, pass:w.pass, ip:w.ip, device:w.device,
poll_id0:sp.poll_id0, poll_id1:sp.poll_id1, sport_src:sp.sport_src,
funk_mode:(data.funk||{}).mode, funk_id:(data.funk||{}).id, funk_ch:(data.funk||{}).ch,
funk_pwr:(data.funk||{}).pwr, funk_rate:(data.funk||{}).rate,
funk_back:((data.funk||{}).back===undefined?undefined:((data.funk||{}).back?1:0))
});

var motorPost=stripUndef({
id:0, source:m.source, vol:m.vol, speed_src:m.speed_src,
motor_mode:m.mode, toggle:m.toggle,
rpm_min:m.rpm_min, rpm_max:m.rpm_max, shutdown_s:m.shutdown_s,
ramp:m.ramp, deadband:m.deadband
});

var soundPosts=(data.sounds||[]).map(function(sd){
return stripUndef({ id:sd.id, source:sd.source, vol:sd.vol, mode:sd.mode });
});

var steps=[
function(next){ xpost('/api/config', settingsPost, function(){ next(); }); },
function(next){ xpost('/api/sound', motorPost, function(){ next(); }); }
];
soundPosts.forEach(function(p){
if(p.id===undefined) return;
steps.push(function(next){ xpost('/api/sound', p, function(){ next(); }); });
});
var sf=data.sound_files;
if(sf) Object.keys(sf).forEach(function(k){
steps.push(function(next){ xpost('/api/soundmap',{slot:k,file:sf[k]||''},function(){ next(); }); });
});
steps.push(function(next){ xget('/save',0,function(){ next(); }); });

toast('Import laeuft...');
runSteps(steps,function(){
loadConfig();
toast('Konfiguration importiert');
});
}

function flashBackupSave(){
collectConfig().then(function(data){
if(!data){ toast('Modul nicht erreichbar',1); return; }
rcBackupSave(data,false).then(function(r){
if(r.ok){ toast('Im Modul gesichert'); if(document.getElementById('fb-list').className!=='hidden') flashBackupList(); }
else toast('Sichern fehlgeschlagen: '+rcErrText(r.error),1);
});
});
}
function flashBackupList(){
rcBackupList().then(function(r){
if(!r.ok){ toast('Fehler: '+rcErrText(r.error),1); return; }
var n=rcBackupFill(document.getElementById('fb-select'),r.files);
document.getElementById('fb-list').className=n?'':'hidden';
if(!n) toast('Keine Backups im Modul',1);
});
}
function flashBackupRestore(){
var sel=document.getElementById('fb-select');
if(!sel.value) return;
var label=sel.selectedOptions[0].textContent;
rcBackupGet(sel.value).then(function(data){
if(!data||!data.settings||!data.motor||!data.sounds){
toast('Backup enthaelt keine gueltige Modul-Konfiguration',1); return;
}
if(!confirm('Aktuelle Konfiguration (inkl. WLAN-Zugangsdaten) durch dieses Backup ersetzen?\n'+label)) return;
importConfigData(data);
});
}
function flashBackupDelete(){
var sel=document.getElementById('fb-select');
if(!sel.value||!confirm('Backup im Modul loeschen?\n'+sel.selectedOptions[0].textContent)) return;
rcBackupDelete(sel.value).then(function(r){
if(r.ok){ toast('Backup geloescht'); flashBackupList(); }
else toast('Loeschen fehlgeschlagen: '+rcErrText(r.error),1);
});
}

function uploadOtaFile(file){
var prog=document.getElementById('ota-progress');
if(prog) prog.className='row';
rcOtaUpload(file,document.getElementById('ota-status'),document.getElementById('ota-file'),function(ok){
toast(ok?'Firmware-Update erfolgreich, Modul startet neu':'Update fehlgeschlagen',ok?0:1);
},function(){ return rcBackupSnapshot(collectConfig); });   // v0.04: vorher Backup im Flash
}

function onWifiAlwaysOnChange(){
var always = document.getElementById('w-always-on');
var on = always ? always.checked : false;
var hint = document.getElementById('wifi-auto-overridden-hint');
if(hint) hint.className = on ? '' : 'hidden';
['w-auto-enable','w-auto-timeout'].forEach(function(id){
var el=document.getElementById(id);
if(el){ el.disabled=on; el.style.opacity = on ? '0.5' : '1'; }
});
}
function saveWifi(){
var d={ ssid:gv('w-ssid'), pass:gv('w-pass'), ip:gv('w-ip'), device:gv('w-dev'),
wifi_always_on: document.getElementById('w-always-on').checked?1:0,
wifi_auto_enable: document.getElementById('w-auto-enable').checked?1:0,
wifi_auto_timeout: gi('w-auto-timeout') };
xpost('/api/config',d,function(r){
try{var p=JSON.parse(r);if(p.ok){
if(cfg.wifi) cfg.wifi=Object.assign(cfg.wifi,{ssid:d.ssid,pass:d.pass,ip:d.ip,device:d.device,
always_on:d.wifi_always_on,auto_enable:d.wifi_auto_enable,auto_timeout:d.wifi_auto_timeout});
toast('WiFi gespeichert');return;}}catch(e){}
toast('Fehler',1);
});
}
function toggleWifiNow(){
var turnOn = !(dbg.wifi && dbg.wifi.active);
xpost('/api/wifi_enable',{on:turnOn},function(r){
try{
var d=JSON.parse(r);
dbg.wifi = dbg.wifi || {}; dbg.wifi.active = d.active;
renderWifiLiveStatus();
toast(d.active?'WLAN eingeschaltet':'WLAN ausgeschaltet');
}catch(e){ toast('Fehler',1); }
});
}
function renderWifiLiveStatus(){
var active = !!(dbg.wifi && dbg.wifi.active);
var st=document.getElementById('wifi-status-now');
var btn=document.getElementById('wifi-toggle-btn');
if(st) st.textContent = active ? 'Ein' : 'Aus';
if(btn) btn.textContent = active ? 'WLAN jetzt ausschalten' : 'WLAN jetzt einschalten';
}
function fillPid(id,cur){
var el=document.getElementById(id); if(!el) return;
el.innerHTML='';
RC_SPORT_IDS.split(';').forEach(function(t,i){var o=document.createElement('option');
o.value=('0'+RC_SPORT_POLL[i].toString(16).toUpperCase()).slice(-2);o.textContent=t;el.appendChild(o);});
el.value=String(cur||'A1').toUpperCase();
}
function saveLipo(){
var d={ poll_id0:gv('pid0'), poll_id1:gv('pid1'), sport_src:parseInt(gv('psrc'),10)||0 };
xpost('/api/config',d,function(r){
try{var p=JSON.parse(r);if(p.ok){
if(cfg.sport) cfg.sport=Object.assign(cfg.sport,d);
toast('S.Port gespeichert');return;}}catch(e){}
toast('Fehler',1);
});
}

fillSel('m-src', srcGroups());
fillSel('m-spd', spdGroups());
fillSel('s-src', srcGroups());
fillModAdr(); fillGroupAdr('mkan-adr0'); fillGroupAdr('mkan-adr1');
buildSndTabs();
loadConfig();
loadSoundFileStatus(); // Datei-Status initial laden (Tab "Motor" ist beim Start aktiv)
</script>
</body>
</html>)HTML";
