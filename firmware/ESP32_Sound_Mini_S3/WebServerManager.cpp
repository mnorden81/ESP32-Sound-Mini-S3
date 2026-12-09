// WebServerManager.cpp - Weboberflaeche, REST-API und OTA-Update fuer
// ESP32-RC-Sound. Das komplette UI (HTML/CSS/JS) liegt im Flash (PROGMEM,
// RCSOUND_HTML) - server.send_P() streamt es direkt ohne RAM-Kopie oder
// String-Allokation pro Request.
#include "WebServerManager.h"
#include "config.h"
#include "pins.h"          // v0.09: HAS_PORT_C
#include <Arduino.h>
#include "XT_I2S_Audio.h"
#include "src/RC_Common/sport_lipo.h"
#include "src/RC_Common/gps_speed.h"
#include "src/RC_Common/CRSF_ESP32/crsf_esp32.h"
#include "src/RC_Common/uart_roles.h"
#include "src/RC_Common/web_common.h"   // OTA-Update, /rc_common.js (RC_Common)
#include "src/RC_Common/config_backup.h"   // v0.04: Einstellungs-Backups im Flash
#include "sound_store.h"     // Sound-Speicher (Flash)
#include "wav_check.h"       // v0.17: WAV-Kopf beim Hochladen pruefen
#include "mem_info.h"        // v0.06: Speicherbelegung Flash/RAM
#include "sound_map.h"       // v0.12: Sound-Zuordnung
#include "src/RC_Common/funk_link.h"   // v0.14: Funk (ESP-NOW)
#include "src/RC_Common/factory_reset.h"   // v0.19: Werkseinstellung
extern FunkLink funk;
extern uint8_t FunkMode_boot;

// Zugriff auf die CRSF-Instanz aus dem Hauptsketch (fuer Diagnose-Zaehler)
extern CRSF crsf;
extern bool gpsPinConflict; // beim Mini immer false (kein SBUS), bleibt fuer das Web-JSON
// Die tatsaechlich AKTIVEN (seit dem letzten Neustart geladenen) Port B/C-
// Werte - koennen von config.PortB_Role/PortC_Role abweichen, wenn
// seitdem ueber Web/Lua etwas geaendert, aber noch nicht neu gestartet
// wurde (siehe Erklaerung in ESP32_Sound_Mini_S3.ino).
extern uint8_t PortB_Role_boot;
extern uint8_t PortC_Role_boot;
extern bool PortC_Duplicate_boot;

// ── PROGMEM HTML ─────────────────────────────────────────────────────────
// Das komplette UI liegt im Flash (PROGMEM). server.send_P() streamt es
// direkt ohne RAM-Kopie. Keine String-Allokation mehr pro Request.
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

<!-- ═══ MOTOR ═══════════════════════════════════════════════════════════ -->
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
  <!-- Loop-/Standgas-/Start-Sound-Dateien verwalten (Upload+Loeschen),
       analog zur Sound-Datei-Verwaltung im Tab "Sounds". -->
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

<!-- ═══ SOUNDS ══════════════════════════════════════════════════════════ -->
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
  <!-- WAV-Datei fuer den aktuell ausgewaehlten Sound-Slot direkt per WLAN auf
       den Sound-Speicher (Flash) hochladen. Nutzt
       den bestehenden SD-Mutex (siehe handleApiSoundUploadData()), damit
       kein Konflikt mit laufender Sound-Wiedergabe entsteht. Zusaetzlich
       Status (vorhanden/Groesse) und Loeschen. -->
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

<!-- ═══ SPEICHER (v0.12: Sound-Zuordnung) ════════════════════════════ -->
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

<!-- ═══ EINSTELLUNGEN ═══════════════════════════════════════════════════ -->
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
  <!-- Sound-Speicher: Flash (LittleFS), Platz aus /api/config. Das Mini
       hat keine SD-Karte (bis v0.03 Auswahl Auto/Flash/SD). -->
  <div class="card" id="c-storage">
    <div class="card-title">Sound-Speicher (Flash)</div>
    <div style="font-size:12px;color:var(--sub)" id="storage-info">-</div>
    <div style="font-size:12px;color:var(--sub);margin-top:8px">
      Sounds und Konfigurations-Backups liegen im Flash des Moduls.
    </div>
  </div>
  <hr>
  <!-- Port B (Hardware-UART1) und Port C (Hardware-UART0), Rolle je Port
       waehlbar, Pins siehe pins.h. -->
  <!-- v0.14: Funk (ESP-NOW), wie Multiswitch v5.04 -->
  <div class="card" id="c-funk">
    <div class="card-title">Funk (ESP-NOW)</div>
    <div class="row" style="margin-bottom:10px">
      <span class="lbl">Betrieb</span>
      <select id="fk-mode" onchange="onFunkMode()">
        <option value="0">Kabel (ohne Funk)</option>
        <option value="1">Kabel + Funk (Zentrale)</option>
        <option value="2">Funk (Teilnehmer)</option>
      </select>
    </div>
    <div id="fk-rows">
    <div class="row"><span class="lbl">Fahrzeug-Kennung</span><input type="number" id="fk-id" min="1" max="255" style="width:90px"></div>
    <div class="row"><span class="lbl">Funkkanal</span><select id="fk-ch"></select></div>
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
      <!-- Optionen kommen zur Laufzeit vom Geraet (s.portb_options in
           /api/config, siehe fillSelFlat() weiter unten) - dieselbe Liste
           wie im CRSF/Lua-Menue und in allen anderen Modulen (RC_Common,
           uart_roles.h). -->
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
    <div style="color:var(--yellow);font-size:12px;margin-top:8px">
      &#9888; Aenderungen an Port B/C wirken erst nach einem Neustart des Moduls.
    </div>
  </div>
  <button class="btn btn-p" onclick="saveSettings()">Speichern</button>

  <!-- Konfiguration Export/Import: komplette Geraetekonfiguration (Sounds,
       Motor, RC-System, Port B/C, WLAN, ...) als JSON sichern bzw. aus einer
       zuvor exportierten Datei wiederherstellen - z.B. vor einem Firmware-
       Update oder um mehrere Module baugleich zu konfigurieren. -->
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
    <!-- v0.04: Backup im Flash des Moduls (RC_Common config_backup, Ordner
         /backup im LittleFS neben den Sounds). Das Mini hat keine SD-Karte.
         Automatisch zusaetzlich vor jedem Import und Firmware-Update. -->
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

  <!-- Firmware-Update direkt per WLAN (OTA) - .bin-Datei hochladen, Firmware
       landet im inaktiven OTA-Segment, Modul startet danach neu. Schlaegt
       der Upload fehl/wird er abgebrochen, bootet unveraendert mit der
       bisherigen Firmware weiter (siehe RC_Common/web_common.cpp). -->
  <!-- v0.19: Werkseinstellung mit Rueckhol-Kopie (RC_Common rcFactoryCard) -->
  <div class="card" style="margin-top:10px">
    <div class="card-title">Werkseinstellung</div>
    <div id="rc-factory"></div>
  </div>
  <div class="card" id="c-ota" style="margin-top:10px">
    <div class="card-title">Firmware-Update (OTA)</div>
    <div style="font-size:12px;color:var(--sub);margin-bottom:10px">
      Spielt eine mit PlatformIO gebaute .bin-Datei direkt per WLAN auf das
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

<!-- ═══ WIFI ════════════════════════════════════════════════════════════ -->
<!-- v0.14: Funk (ESP-NOW), nur sichtbar, wenn Funk an ist -->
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

  <!-- "WLAN dauerhaft an" - schaltet den AP beim Booten fest ein und haelt
       ihn dauerhaft an; ueberstimmt die BOOT-Taste, den manuellen Schalter
       und den Auto-Failsafe weiter unten komplett (siehe config.WifiAlwaysOn
       in config.h, wifiFailsafeCheck()/setup() in ESP32_Sound_Mini_S3.ino).
       Default AN. -->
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

  <!-- Manueller WLAN-Schalter - schaltet den AP sofort ein/aus, ohne
       Neustart und ohne das Boot-Verhalten (BOOT-Taste, siehe pins.h) zu aendern
       (siehe handleApiWifiEnable() in WebServerManager.cpp). -->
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

  <!-- WLAN automatisch aktivieren, wenn ueber die eingestellte Zeit kein
       gueltiges RC-Signal anliegt (siehe wifiFailsafeCheck() in
       ESP32_Sound_Mini_S3.ino) - z.B. wenn kein Sender gebunden ist. -->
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

<!-- ═══ LIPO ════════════════════════════════════════════════════════════ -->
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
    <div style="font-size:11px;color:var(--sub);margin-bottom:10px">Nummer der Zellspannungen im Sender (Sensor 1 und 2). Haben mehrere Module LiPo-Sensoren, jedem Modul eine eigene Quelle geben. Wirkt sofort.</div>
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

<!-- ═══ DEBUG ════════════════════════════════════════════════════════════ -->
<div id="tab-debug" class="hidden">
  <div class="card">
    <div style="display:flex;align-items:center;justify-content:space-between;margin-bottom:10px">
      <span class="card-title" style="margin:0">BUS Kan&auml;le</span>
      <button class="btn btn-s" style="width:auto;padding:4px 12px;margin:0;font-size:11px" onclick="loadDebug()">&#8635; Aktualisieren</button>
    </div>
    <div class="dbg-grid" id="dbg-ch"></div>
  </div>
  <!-- v0.06: Speicherbelegung (Flash und RAM), aus /api/debug "mem" -->
  <div class="card">
    <div class="card-title">Speicherbelegung</div>
    <div id="dbg-mem"></div>
  </div>
  <div class="card">
    <div class="card-title">WAV Dateien</div>
    <div id="dbg-wav"></div>
  </div>
  <!-- v0.07: alle Dateien im Flash mit Groesse, aus /api/debug "fsfiles" -->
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

// ─── Toast ────────────────────────────────────────────────────────────────
var toastTmr=0;
// Fehlercodes der /api/sound*-Endpunkte in Klartext (Begruendung siehe
// handleApiSoundUploadData() im C++-Teil).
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

// ─── Tab-Navigation ───────────────────────────────────────────────────────
function showTab(t){
  TABS.forEach(function(n){
    var el=document.getElementById('tab-'+n);
    if(el) el.className=(n===t?'':'hidden');
  });
  document.querySelectorAll('.tab').forEach(function(el,i){
    el.className='tab'+(TABS[i]===t?' active':'');
  });
  // "wifi" ist hier mit aufgenommen, damit die Karte "WLAN jetzt" den
  // aktuellen AP-/RC-Signal-Zustand zeigt (kommt ueber /api/debug, siehe
  // dbg.wifi in loadDebug()/renderWifiLiveStatus()).
  if(t==='debug'||t==='lipo'||t==='wifi') loadDebug();
  clearInterval(lipoTmr); lipoTmr=0;
  if(t==='lipo'||t==='debug'||t==='wifi') lipoTmr=setInterval(loadDebug,2000);
  // Datei-Status (vorhanden/Groesse) beim Betreten von Motor/Sounds aktuell
  // halten - z.B. wenn parallel per SD-Backup/-Karte etwas geaendert wurde.
  if(t==='motor'||t==='sounds') loadSoundFileStatus();
  if(t==='store') loadSoundLib();   // v0.12: Sound-Zuordnung
  clearInterval(funkTmr); funkTmr=0;
  if(t==='funk'){ loadFunk(); funkTmr=setInterval(loadFunk,1000); }   // v0.14
}

// ─── XHR-Helfer ──────────────────────────────────────────────────────────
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

// ─── Dropdown-Optionen ───────────────────────────────────────────────────
// Dropdown-Gruppen – aufgeteilt damit V3/V4 filtern kann
var G_BUS_LOW ={l:'BUS Kanal Low', o:function(){var a=[];for(var i=0;i<16;i++)a.push([i,'BUS Kanal Low '+(i<9?'0':'')+(i+1)]);return a;}()};
var G_BUS_HIGH={l:'BUS Kanal High',o:function(){var a=[];for(var i=0;i<16;i++)a.push([20+i,'BUS Kanal High '+(i<9?'0':'')+(i+1)]);return a;}()};
var G_EK      ={l:'Einkanal',      o:function(){var a=[];for(var i=0;i<8;i++)a.push([70+i,'Einkanal '+(i<9?'0':'')+(i+1)]);return a;}()};
// "MKan" 80-95 (2 CRSF-Gruppenadressen x 8 Einzelschalter, siehe
// ESP32_Sound_Mini_S3.ino) - eine der Quellgruppen fuer Sound 1-4.
var G_MKAN    ={l:'Mehrfachkanal (MKan)', o:function(){var a=[];for(var i=0;i<16;i++)a.push([80+i,'MKan '+(i<9?'0':'')+(i+1)]);return a;}()};
var G_OPT     ={l:'Optionen',      o:[[200,'Dauerbetrieb an'],[999,'Deaktiviert']]};
var G_OPT_D   ={l:'Optionen',      o:[[999,'Deaktiviert']]};
var G_BUS_SPD ={l:'BUS Kanal',     o:function(){var a=[];for(var i=0;i<16;i++)a.push([i,'BUS Kanal '+(i<9?'0':'')+(i+1)]);return a;}()};

// Nur CRSF: BUS-Kanaele, Einkanal, MKan und Optionen.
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
// Flache Optionsliste (Index == value), anders als fillSel() oben, das nur
// gruppierte <optgroup>-Daten kennt. Fuer Port-B-Modus genuegt eine flache
// Liste - Reihenfolge/Index kommt direkt vom Geraet (s.portb_options,
// ";"-getrennt, siehe uartRoleOptions() in RC_Common/uart_roles.h),
// damit Web-UI und CRSF/Lua-Menue garantiert dieselbe Liste zeigen.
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
// Die 2 MKan-Gruppenadressen (config.EK_Gruppen_Adresse[0..1]) - wie
// mod-adr eine WM/CRSF-Adresse 0-20, zusaetzlich "Deaktiviert" (255), damit
// eine ungenutzte Gruppe bewusst abgeschaltet werden kann.
function fillGroupAdr(id){
  var sel=document.getElementById(id); sel.innerHTML='';
  for(var i=0;i<=20;i++){var o=document.createElement('option');o.value=i;o.textContent=i;sel.appendChild(o);}
  var od=document.createElement('option');od.value=255;od.textContent='Deaktiviert';sel.appendChild(od);
}

// ─── Hilfsfunktionen ────────────────────────────────────────────────────
function sv(id,v){var el=document.getElementById(id);if(el)el.value=v;}
function gv(id){var el=document.getElementById(id);return el?el.value:'';}
function gi(id){return parseInt(gv(id))||0;}
function slUpd(sid,lid){var v=gv(sid);document.getElementById(lid).textContent=v;}
function slSet(sid,lid,v){sv(sid,v);if(lid)document.getElementById(lid).textContent=v;}

// Baudrate beim Wechsel der Rolle auf den protokolltypischen Standard
// vorbelegen, bei GPS "Auto". Die Standardwerte kommen vom Geraet
// (s.portb_baud_defaults in /api/config, siehe uartRoleDefaultBaud() in
// RC_Common/uart_roles.h), die Liste mit "Auto" aus /rc_common.js
// (rcFillBaud, ein eigener Wert aus einer Sicherung bleibt erhalten).
var PORTB_BAUD_DEFAULTS = {};
function onPortBMode(){
  var m = gi('portb-mode');
  if (PORTB_BAUD_DEFAULTS[m] !== undefined && PORTB_BAUD_DEFAULTS[m] !== 0 && m !== 4) rcFillBaud(document.getElementById('portb-baud'), PORTB_BAUD_DEFAULTS[m]);
  var row = document.getElementById('row-portb-baud');
  if (row) row.className = 'row'+(m===0?' hidden':'');
}
function onPortCMode(){
  var m = gi('portc-mode');
  if (PORTB_BAUD_DEFAULTS[m] !== undefined && PORTB_BAUD_DEFAULTS[m] !== 0 && m !== 4) rcFillBaud(document.getElementById('portc-baud'), PORTB_BAUD_DEFAULTS[m]);
  var row = document.getElementById('row-portc-baud');
  if (row) row.className = 'row'+(m===0?' hidden':'');
}

// ─── Sound-Tabs ──────────────────────────────────────────────────────────
function buildSndTabs(){
  // 4 Sound-Slots.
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

// ─── Funk (v0.14, RC_Common funk_link, wie Multiswitch v5.04) ─────────────
var funkTmr=0, funkModeCfg=0;
function funkAmp(loss,rssi,ok){ if(!ok)return 'r'; if(loss<1&&rssi>-75)return 'g'; if(loss<=5&&rssi>=-85)return 'y'; return 'r'; }
function fmtLoss(v){return v.toFixed(1).replace('.',',')+' %';}
function fillFunk(f){
  var s=document.getElementById('fk-ch');
  if(!s.options.length) for(var c=1;c<=13;c++) s.add(new Option('Kanal '+c+([1,6,11].indexOf(c)>=0?' (empfohlen)':''),c));
  sv('fk-mode',f.mode);
  funkModeCfg=f.mode;
  sv('fk-id',f.id); sv('fk-ch',f.ch); sv('fk-pwr',f.pwr); sv('fk-rate',f.rate); sv('fk-back',f.back?1:0);
  document.getElementById('tab-btn-funk').style.display=f.boot?'':'none';
  onFunkMode();
}
function onFunkMode(){
  var m=gi('fk-mode');
  document.getElementById('fk-rows').style.display=m?'':'none';
  document.getElementById('fk-row-rate').style.display=m===1?'':'none';
  document.getElementById('fk-row-back').style.display=m===2?'':'none';
  document.getElementById('fk-help').textContent=m===1
    ?'Zentrale: Kanaele kommen vom Empfaenger am Kabel und gehen zusaetzlich in den Funk. Pro Fahrzeug genau eine Zentrale.'
    :m===2?'Teilnehmer: Kanaele kommen aus dem Funk, der Kabel-Eingang (Port A) bleibt frei. Kennung und Kanal wie bei der Zentrale einstellen.'
    :'Ohne Funk: Kanaele nur vom Kabel (Port A).';
}
function saveFunk(){
  var id=Math.max(1,Math.min(255,gi('fk-id')||1));
  var d={funk_mode:gi('fk-mode'),funk_id:id,funk_ch:gi('fk-ch'),funk_pwr:gi('fk-pwr'),funk_rate:gi('fk-rate'),funk_back:gi('fk-back')};
  xpost('/api/config',d,function(){
    var h=document.getElementById('fk-hint');
    h.textContent='Gespeichert, wirkt nach einem Neustart des Moduls.'; h.style.color='var(--green)';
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

// ─── Config laden ─────────────────────────────────────────────────────────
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
    // Port B/C laden: Options-Liste und Baudraten-Standardwerte kommen vom
    // Geraet (s.portb_options/s.portb_baud_defaults) - Dropdown wird deshalb
    // ERST befuellt, dann erst der gespeicherte Wert gesetzt.
    fillSelFlat('portb-mode', s.portb_options);
    fillSelFlat('portc-mode', s.portb_options);
    PORTB_BAUD_DEFAULTS = s.portb_baud_defaults || {};
    sv('portb-mode', s.portb_role); rcFillBaud(document.getElementById('portb-baud'), s.portb_baud);
    sv('portc-mode', s.portc_role); rcFillBaud(document.getElementById('portc-baud'), s.portc_baud);
    var rb=document.getElementById('row-portb-baud'); if(rb) rb.className='row'+(s.portb_role===0?' hidden':'');
    var rc=document.getElementById('row-portc-baud'); if(rc) rc.className='row'+(s.portc_role===0?' hidden':'');
    var pd=document.getElementById('portc-dup'); if(pd) pd.style.display=s.portc_dup?'block':'none';
    // v0.09: ESP32-C3 hat keinen Port C -> Zeilen ausblenden
    if(s.portc_present===0){ ['portc-mode','portc-baud'].forEach(function(id){var e=document.getElementById(id); if(e&&e.parentNode) e.parentNode.style.display='none';}); if(pd) pd.style.display='none'; }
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
    // "WLAN dauerhaft an" (persistiert, siehe c-wifi-always) - Default AN
    var wao=document.getElementById('w-always-on');
    if(wao) wao.checked = (w.always_on===undefined) ? true : !!w.always_on;
    // WLAN-Failsafe-Einstellungen (persistiert, siehe c-wifi-auto)
    var wae=document.getElementById('w-auto-enable');
    if(wae) wae.checked = !!w.auto_enable;
    sv('w-auto-timeout', w.auto_timeout);
    onWifiAlwaysOnChange();
    var sp=cfg.sport;
    fillPid('pid0',sp.poll_id0); fillPid('pid1',sp.poll_id1);
    rcFillSelect(document.getElementById('psrc'),RC_SPORT_SRC,sp.sport_src||0);
  });
}

// ─── Debug / LiPo laden ─────────────────────────────────────────────────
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
  // Speicherbelegung: Balken = belegter Anteil, ab 90 % gelb, ab 98 % rot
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
    // v0.07: Text und Prozent zeigen beide den BELEGTEN Anteil, frei extra
    h+=bar('RAM',m.heap_size-m.heap_free,m.heap_size,'belegt '+kb(m.heap_size-m.heap_free)+' von '+kb(m.heap_size)+', frei '+kb(m.heap_free)+', min frei '+kb(m.heap_min));
    h+=m.psram_size?bar('PSRAM',m.psram_size-m.psram_free,m.psram_size,'belegt '+mb(m.psram_size-m.psram_free)+' von '+mb(m.psram_size)+', frei '+mb(m.psram_free))
                   :'<div class="row"><span class="lbl">PSRAM</span><span class="badge bg-s">nicht erkannt</span></div>';
    h+='<div style="font-size:11px;color:var(--sub)">Firmware: Platz in der App-Partition (OTA). Sounds: Flash-Dateisystem mit Sounds und Backups. Prozent = belegter Anteil. RAM: min frei = kleinster freier Wert seit dem Start.</div>';
    me.innerHTML=h;
  }
  // v0.07: Datei im Flash vorhanden (mit Groesse) statt "gerade geoeffnet"
  var wv=document.getElementById('dbg-wav');
  if(wv&&dbg.wav){
    var h='';
    dbg.wav.forEach(function(f){
      h+='<div class="row"><span class="lbl">'+f.n+'</span><span class="badge '+(f.e?'bg-g':'bg-r')+'">'+(f.e?Math.round(f.s/1024)+' KB':'fehlt')+'</span></div>';
    });
    wv.innerHTML=h;
  }
  // v0.07: alle Dateien im Flash-Speicher (Sounds, Backups, evtl. Reste)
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
    var g=dbg.gps;
    if(!g.active){gp.innerHTML='<div class="row"><span class="lbl">Status</span><span class="badge bg-r">Kein Port auf GPS</span></div>';}
    else{gp.innerHTML='<div class="row"><span class="lbl">Baudrate</span><span style="font-family:var(--mono)">'+(g.auto?'Auto ':'')+(g.locked?g.baud:'sucht …')+'</span></div>'+
      '<div class="row"><span class="lbl">Fix</span><span class="badge '+(g.fix?'bg-g':'bg-r')+'">'+(g.fix?'OK':'kein Fix')+'</span></div>'+
      '<div class="row"><span class="lbl">Satelliten</span><span style="font-family:var(--mono)">'+g.sats+'</span></div>'+
      '<div class="row"><span class="lbl">Geschwindigkeit</span><span style="font-family:var(--mono)">'+g.speed+' km/h</span></div>';}
  }
  // S.Port Diagnose (Learning aus ESP32-GPS-Telemetry): zeigt nicht nur
  // online/offline, sondern WARUM ein Sensor ggf. nicht online geht.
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
    else if(s.valid_frames==0 && s.no_response>0) hint='Polls werden gesendet, aber es kommt nie ein gueltiges DATA_FRAME zurueck - passt die konfigurierte Physical ID (Seite 12) zu den tatsaechlich angeschlossenen FLVSS/MLVSS-Sensoren?';
    else if(s.crc_errors>s.valid_frames) hint='Viele CRC-Fehler im Verhaeltnis zu gueltigen Frames - deutet auf Stoerungen oder eine wacklige Verbindung hin.';
    if(hint) h+='<div style="font-size:11px;color:var(--sub);margin-top:8px">'+hint+'</div>';
    sd.innerHTML=h;
  }
  // CRSF Diagnose (Learning aus ESP32-GPS-Telemetry)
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
    h+='<div class="row"><span style="font-weight:700">Pack '+(i+1)+'</span>';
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

// ─── Speichern ────────────────────────────────────────────────────────────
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
      // Lokalen cfg-Cache synchron halten, sonst zeigt ein Tab-Wechsel wieder den
      // alten (veralteten) Wert an, obwohl am Geraet bereits korrekt gespeichert ist.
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
// ─── Sound-Dateien und Sound-Zuordnung (v0.12) ─────────────────────────
// Jede Datei behaelt ihren Namen; welche Datei auf welchem Platz spielt,
// steht im Modul (Sound-Zuordnung, /api/soundmap). Plaetze: "loop",
// "shut", "start", "1".."N". sndSlots ist ein Client-Cache von
// /api/soundfiles (Platz -> {file,exists,size}) fuer die Tabs Motor/Sounds,
// sndLib der Inhalt von /api/soundlib fuer den Tab "Speicher".
var sndSlots={}, sndLib=null, sndMaxLen=26, delAsk='';
function curSlotKey(){ return String(curSnd); }
// Dateiname wie im Modul erlaubt: Umlaute ersetzt, Leerzeichen -> _,
// nur A-Z a-z 0-9 _ -, hoechstens sndMaxLen Zeichen + ".wav"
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
// Hochladen: behaelt den (angepassten) Originalnamen. slot = Platz, dem die
// Datei gleich zugeordnet wird ('' = nur speichern).
// v0.17: WAV-Kopf im Browser pruefen, BEVOR hochgeladen wird (gleiche
// Grenzen wie der Abspieler und wav_check.h im Modul). cb({err:[],warn:[]}).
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
// Loescht die Datei, die auf dem Platz liegt (auch auf anderen Plaetzen
// mit derselben Datei wird es dann still).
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

// ─── Tab "Speicher": alle Sounds, Zuordnung per Auswahlliste ─────────────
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
  // v0.17: Hinweis, wenn ein Platz auf eine fehlende Datei zeigt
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
    // v0.17: Loeschschutz - belegte Datei zeigt "Belegt" statt "Loeschen"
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
  // v0.17: belegte Datei - erster Klick zeigt die Plaetze, zweiter schliesst
  // den Hinweis wieder; geloescht wird nur ueber "Plaetze leeren und loeschen"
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
    // Kein zusaetzliches /save noetig - handleApiConfigPost() markiert die
    // Konfiguration serverseitig als "dirty", der eigentliche NVS-Schreib-
    // vorgang folgt automatisch ueber die debounced+cooldown-geschuetzte
    // Pruefung in loop() (seit v7.16, siehe dortigen Kommentar) - genau wie
    // bei /api/sound.
    try{var p=JSON.parse(r);if(p.ok){
      // Komplett neu von /api/config laden, damit die Anzeige den vom
      // Server tatsaechlich uebernommenen (begrenzten) Werten entspricht.
      loadConfig();
      toast('Einstellungen gespeichert');return;}}catch(e){}
    toast('Fehler',1);
  });
}

// ─── Konfiguration Export/Import ─────────────────────────────────────────
// Export: liest /api/config (dieselbe JSON-Struktur, die auch loadConfig()
// nutzt) und bietet sie als Datei zum Download an - ganz normaler Download
// im echten Browser des Nutzers (dieser Webserver laeuft auf dem Modul
// selbst, keine Sandbox-Einschraenkung wie in einer Vorschau-Umgebung).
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
// v0.04: dieselben Daten fuer das Backup im Flash, als Promise (null =
// Modul nicht erreichbar oder Antwort kein JSON)
function collectConfig(){
  return new Promise(function(res){
    var x=new XMLHttpRequest();
    x.open('GET','/api/config',true);
    x.onload=function(){ try{ res(JSON.parse(x.responseText)); }catch(e){ res(null); } };
    x.onerror=function(){ res(null); };
    x.send();
  });
}

// Import: Datei einlesen, grob validieren, bestaetigen lassen (WLAN-Zugangs-
// daten werden mit ueberschrieben), dann Schritt fuer Schritt einspielen.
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
  // Sonst laesst sich dieselbe Datei kein zweites Mal auswaehlen (onchange
  // feuert bei unveraendertem value nicht erneut).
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

// /api/config und /api/sound sind bewusst einfache Key/Value-Endpunkte ohne
// Array-Unterstuetzung (siehe handleApiConfigPost()/handleApiSound() in
// WebServerManager.cpp) - der Import laeuft daher als Kette einzelner POSTs:
// einmal /api/config fuer die globalen Einstellungen, einmal /api/sound fuer
// Motor (id 0), dann /api/sound je Sound-Slot, zum Schluss ein einzelnes
// /save (statt 5x einzeln auf den Flash zu schreiben).
// v0.04: vorher den bisherigen Stand automatisch im Flash sichern
function importConfigData(data){
  toast('Sichere bisherigen Stand...');
  rcBackupSnapshot(collectConfig).then(function(){ importConfigRun(data); });
}
function importConfigRun(data){
  var s=data.settings||{}, w=data.wifi||{}, sp=data.sport||{}, m=data.motor||{};

  var settingsPost=stripUndef({
    modul_adr:s.modul_adr,
    mkan_adr0:s.mkan_adr0, mkan_adr1:s.mkan_adr1,
    // portb_mode/portc_mode: Sicherungen bis v0.02 (alte Nummern, Geraet
    // rechnet um); portc_gps: Sicherung von v0.01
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

  // Feldname-Stolperfalle: /api/config liefert Motor-throttle_mode als
  // "mode" (siehe handleApiConfig()), /api/sound erwartet dafuer aber
  // "motor_mode" - "mode" ist dort bereits fuer Mode_Sound[0] belegt (im
  // Motor-Tab der Weboberflaeche gar nicht angezeigt). Deshalb hier bewusst
  // NICHT 1:1 durchgereicht, sondern umbenannt.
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
  // v0.12: Sound-Zuordnung (fehlt in Sicherungen bis v0.11 -> bleibt wie sie ist)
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

// ─── Backup im Flash des Moduls (v0.04, RC_Common config_backup) ───────
// Ersetzt die SD-Backups (das Mini hat keine SD-Karte). Wiederherstellen
// laeuft ueber dieselbe importConfigData() wie der Import aus einer Datei.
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

// Firmware-Update per WLAN (OTA) - echtes multipart/form-data wie beim
// Sound-Upload (uploadSoundFile()), aber an /api/otaupdate; nach Erfolg
// startet das Modul selbst neu (siehe RC_Common/web_common.cpp) - die Verbindung bricht dabei kurz ab, das wird dem
// Nutzer hier erklaert statt als Fehler angezeigt.
function uploadOtaFile(file){
  // v0.03: gemeinsamer Upload aus /rc_common.js (RC_Common)
  var prog=document.getElementById('ota-progress');
  if(prog) prog.className='row';
  rcOtaUpload(file,document.getElementById('ota-status'),document.getElementById('ota-file'),function(ok){
    toast(ok?'Firmware-Update erfolgreich, Modul startet neu':'Update fehlgeschlagen',ok?0:1);
  },function(){ return rcBackupSnapshot(collectConfig); });   // v0.04: vorher Backup im Flash
}

// Graut die Auto-Failsafe-Karte aus, solange "WLAN dauerhaft an" aktiv ist -
// diese Einstellungen wirken dann nicht (siehe wifiFailsafeCheck()).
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
// Manueller WLAN-Schalter (Karte "WLAN jetzt") - schaltet ueber
// /api/wifi_enable sofort um, ohne die Konfiguration zu beruehren.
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
// Zeigt den aktuellen (Laufzeit-)WLAN-Zustand aus dbg.wifi (kommt ueber
// /api/debug, siehe loadDebug() - wird beim Betreten des Tabs "WiFi" und
// danach alle 2s aktualisiert, siehe showTab()).
function renderWifiLiveStatus(){
  var active = !!(dbg.wifi && dbg.wifi.active);
  var st=document.getElementById('wifi-status-now');
  var btn=document.getElementById('wifi-toggle-btn');
  if(st) st.textContent = active ? 'Ein' : 'Aus';
  if(btn) btn.textContent = active ? 'WLAN jetzt ausschalten' : 'WLAN jetzt einschalten';
}
// S.Port Physical ID als Auswahl (Liste aus /rc_common.js), Wert = Poll-Byte hex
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

// ─── Init ────────────────────────────────────────────────────────────────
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


WebServer     WebServerManager::server(80);
int           WebServerManager::Menu             = 0;
String        WebServerManager::valueString      = "";
unsigned long WebServerManager::lastSdActivityMs = 0;

// v7.16: Cooldown-Dauer nach einer SD-Schreiboperation, bevor der naechste
// blockierende NVS-Flash-Schreibvorgang (saveConfigForce(), siehe loop() in
// ESP32_Sound_Mini_S3.ino) zugelassen wird. Feldbefund: ohne Stuetzkondensator am
// Modul (Versorgung ueber lange, duenne Leitung vom Empfaenger-BEC)
// reichte ein SD-Upload direkt gefolgt von einem sofortigen Config-Save aus,
// um einen Brownout-Reset-Loop auszuloesen; ein paar Sekunden Abstand (in
// der Praxis durch Umschalten zwischen Sound-Slots erzeugt) behoben es
// zuverlaessig. 3000ms bildet das nach.
static constexpr unsigned long SD_SAVE_COOLDOWN_MS = 3000;

void WebServerManager::markSdActivity() { lastSdActivityMs = millis(); }

bool WebServerManager::sdActivityCooldownActive() {
  return lastSdActivityMs != 0 && (millis() - lastSdActivityMs) < SD_SAVE_COOLDOWN_MS;
}

extern bool          Sound_on_web[RCSOUND_NUM_SLOTS];
extern uint16_t      channel_output[16];
extern XT_Wav_Class  Sound_loop;
extern XT_Wav_Class  Sound_shut;
extern XT_Wav_Class  Sound_start;
// Pointer-Array Sounds[] (Index 0=Motor/ungenutzt, 1..4=Sound1..Sound4,
// siehe ESP32_Sound_Mini_S3.ino) - deckt alle RCSOUND_NUM_SLOTS-1 Sounds ab.
extern XT_Wav_Class* Sounds[RCSOUND_NUM_SLOTS];
extern char          versionString[6];
extern bool          isValidEinSource(int c); // siehe ESP32_Sound_Mini_S3.ino
extern bool          BUS_OK; // fuer den WLAN-Live-Status in handleApiDebug(), siehe unten

// storedApSsid/-Password merken sich die Zugangsdaten aus begin() fuer
// einen spaeteren enableAP()-Aufruf (WLAN kann jederzeit zur Laufzeit
// gestartet werden, nicht nur beim Booten), apActive haelt den aktuellen
// (Laufzeit-)Zustand fest.
static char storedApSsid[32]     = "";
static char storedApPassword[64] = "";
static bool apActive             = false;

// URL-Dekodierung
String WebServerManager::urlDecode(const String& s) {
  String result = "";
  result.reserve(s.length());
  for (int i = 0; i < (int)s.length(); i++) {
    if (s[i] == '+') { result += ' '; }
    else if (s[i] == '%' && i+2 < (int)s.length()) {
      char hex[3] = { s[i+1], s[i+2], 0 };
      result += (char)strtol(hex, nullptr, 16);
      i += 2;
    } else { result += s[i]; }
  }
  return result;
}

// ── Routen registrieren - IMMER aus setup() aufgerufen, unabhaengig vom ──
// WifiPin-Zustand: das eigentliche Ein-/Ausschalten von AP-Funk und
// Webserver-Socket macht enableAP()/disableAP() weiter unten, getrennt
// davon. Registrierung der Routen selbst ist billig (nur Lambda-Zeiger in
// einer internen Liste), unabhaengig vom WLAN-Zustand jederzeit unkritisch.
void WebServerManager::begin(const char* apSsid, const char* apPassword) {
  strncpy(storedApSsid,     apSsid,     sizeof(storedApSsid)-1);     storedApSsid[sizeof(storedApSsid)-1]=0;
  strncpy(storedApPassword, apPassword, sizeof(storedApPassword)-1); storedApPassword[sizeof(storedApPassword)-1]=0;

  // Alle Requests auf einen Handler
  server.onNotFound([]() { WebServerManager::handleRequest(); });
  server.on("/", []()    { WebServerManager::handleRequest(); });
  server.on("/sport",         []() { WebServerManager::handleSport();     });
  server.on("/api/config", HTTP_GET,  []() { WebServerManager::handleApiConfig(); });
  server.on("/api/config", HTTP_POST, []() { WebServerManager::handleApiConfigPost(); });
  server.on("/api/debug",     []() { WebServerManager::handleApiDebug();  });
  server.on("/api/sound",     []() { WebServerManager::handleApiSound();  });
  // Sound-WAV per WLAN hochladen - zweiter Handler-Parameter ist der
  // eigentliche Upload-Callback (mehrfach pro Request, siehe HTTPUpload-
  // Status in handleApiSoundUploadData()); der erste wird einmal am Ende
  // aufgerufen und schickt die JSON-Antwort.
  server.on("/api/soundupload", HTTP_POST,
            []() { WebServerManager::handleApiSoundUpload(); },
            []() { WebServerManager::handleApiSoundUploadData(); });
  // Datei-Verwaltung - Status aller Sound-Dateien, gezieltes Loeschen einer
  // Sound-Datei.
  server.on("/api/soundfiles",  HTTP_GET,  []() { WebServerManager::handleApiSoundFiles(); });
  server.on("/api/sounddelete", HTTP_POST, []() { WebServerManager::handleApiSoundDelete(); });
  // v0.12: Sound-Zuordnung (Web-Tab "Speicher")
  server.on("/api/soundlib",    HTTP_GET,  []() { WebServerManager::handleApiSoundLib(); });
  server.on("/api/soundmap",    HTTP_POST, []() { WebServerManager::handleApiSoundMap(); });
  // Firmware-Update per WLAN (POST /api/otaupdate), /rc_common.js und
  // /api/uartroles kommen aus RC_Common (web_common.cpp), gleich in allen
  // Modulen. Schreibt in das inaktive OTA-Segment.
  webCommonRegister(server);
  funk.registerWeb(server);   // v0.14: GET /api/funk, POST /api/funk/reset
  // v0.04: Einstellungs-Backups im Flash (/api/backup/*, RC_Common), ersetzt
  // die SD-Backups (das Mini hat keine SD-Karte)
  cfgBackupRegister(server);
  rcFactoryRegister(server);   // v0.19: /api/factory, Werkseinstellung + Rueckholen
  // Manueller WLAN-Schalter (Web-Tab "WiFi"/Lua-Feld 174).
  server.on("/api/wifi_enable", HTTP_POST, []() { WebServerManager::handleApiWifiEnable(); });
  // Ein fehlgeschlagener AP-Start (z.B. WiFi-Treiber/Heap zum Zeitpunkt des
  // Aufrufs noch nicht bereit) ist im Serial-Log sichtbar (siehe enableAP()
  // weiter unten, wo softAP() tatsaechlich aufgerufen wird) - server.on()-
  // Routen muessen trotzdem hier, in begin(), einmalig registriert bleiben.
}

// ── AP tatsaechlich aktivieren (WiFi-Funk + Webserver-Socket) ────────────
// Aufrufbar sowohl beim Booten als auch zur Laufzeit: manuell (Web-Button/
// Lua-Feld 174) oder automatisch bei RC-Signalverlust (siehe
// wifiFailsafeCheck() in ESP32_Sound_Mini_S3.ino). Idempotent - ein bereits
// aktiver AP wird nicht doppelt gestartet. Der Freie-Heap-Log gilt fuer
// JEDEN AP-Start, nicht nur den beim Booten: WiFi.softAP() ist in diesem
// Projekt historisch die stoeranfaelligste Stelle ueberhaupt - ein AP-Start
// spaet im Betrieb (nach den Sound-Puffern, evtl. zusaetzlich fragmentiert
// durch Sound-Uploads) laeuft auf einem deutlich unguenstigeren Heap als
// der sorgfaeltig VOR AllocateSoundBuffers() platzierte Boot-Start - dieser
// Log macht das im Fehlerfall sichtbar.
void WebServerManager::enableAP() {
  if (apActive) return;
  Serial.printf("Freier Heap vor WLAN-Start: %u Bytes\n", (unsigned)ESP.getFreeHeap());
  // v0.14: mit Funk auf dessen Kanal (ein Funkteil fuer beides)
  bool apOk = WiFi.softAP(storedApSsid, storedApPassword, funk.active() ? funk.channel() : 1);
  funk.wifiChanged();
  if (!apOk) Serial.println("!!! FEHLER: WiFi.softAP() fehlgeschlagen !!!");
  IPAddress apIP, gw, subnet(255,255,255,0);
  if (!apIP.fromString(config.WiFi_IP)) apIP.fromString("192.168.1.1");
  gw = apIP;
  WiFi.softAPConfig(apIP, gw, subnet);
  server.begin();
  apActive = true;
  Serial.print("AP gestartet, IP: ");
  Serial.println(WiFi.softAPIP());
}

// ── AP wieder abschalten ──────────────────────────────────────────────────
// Schliesst den Webserver-Socket und schaltet den WLAN-Funk komplett ab
// (softAPdisconnect(true), nicht nur die Verbindungen trennen). Idempotent.
void WebServerManager::disableAP() {
  if (!apActive) return;
  server.stop();
  WiFi.softAPdisconnect(true);   // mit Funk bleibt die STA-Seite (ESP-NOW) an
  funk.wifiChanged();
  apActive = false;
  Serial.println("AP gestoppt.");
}

bool WebServerManager::isApActive() { return apActive; }
// handleApiWifiEnable() (POST /api/wifi_enable) steht weiter unten, in der
// Naehe der SD-Handler - braucht die dort bereits verfuegbaren
// Helfer sendJson()/sendOk() (in dieser Datei erst spaeter definiert).

// ── handleClient(): non-blocking, kehrt sofort zurueck ──────────────────
void WebServerManager::Webpage() {
  server.handleClient();
}

// ── /sport JSON-Endpunkt (LiPo Live-Daten) ──────────────────────────────
void WebServerManager::handleSport() {
  char json[512]; int pos = 0;
  pos += snprintf(json+pos, sizeof(json)-pos, "{");
  for (uint8_t i = 0; i < 2; i++) {
    pos += snprintf(json+pos, sizeof(json)-pos,
      "\"s%u\":{\"online\":%s,\"cells\":%u,\"total\":%.2f,\"min\":%.3f,\"soc\":%u,\"cv\":[",
      i, lipoSensor[i].online ? "true" : "false",
      lipoSensor[i].cellCount, lipoSensor[i].totalVoltage,
      lipoSensor[i].minCell, sportCalcSoC(lipoSensor[i].minCell));
    for (uint8_t c = 0; c < 6; c++)
      pos += snprintf(json+pos, sizeof(json)-pos, "%.3f%s",
        lipoSensor[i].cellVoltage[c], c < 5 ? "," : "");
    pos += snprintf(json+pos, sizeof(json)-pos, "]}%s", i < 1 ? "," : "");
  }
  pos += snprintf(json+pos, sizeof(json)-pos,
    ",\"pid0\":\"%02X\",\"pid1\":\"%02X\"}",
    config.sport_poll_id[0], config.sport_poll_id[1]);
  server.send(200, "application/json", json);
}


// ── JSON-Hilfsfunktionen ──────────────────────────────────────────────────
static void sendJson(WebServer& sv, const String& json) {
  sv.sendHeader("Cache-Control", "no-cache");
  sv.send(200, "application/json", json);
}
static void sendOk(WebServer& sv)  { sendJson(sv, "{\"ok\":true}"); }
static void sendErr(WebServer& sv) { sv.send(400, "application/json", "{\"error\":\"bad request\"}"); }

// jsonGetInt/jsonGetStr sind keine echte JSON-Bibliothek (das waere ein
// groesserer Umbau mit Hardware-Testbedarf), aber der Schluessel muss an
// einer Wortgrenze stehen (davor kein Namens-/Zahlenzeichen), sonst wuerde
// z.B. der Schluessel "mode" faelschlich mitten in "motor_mode" matchen.
// Optionaler Leerraum zwischen ":" und dem Wert wird toleriert.
static bool jsonFindKey(const String& body, const char* key, int& valueStart) {
  String k = "\"" + String(key) + "\"";
  int searchFrom = 0;
  for (;;) {
    int pos = body.indexOf(k, searchFrom);
    if (pos < 0) return false;
    // Zeichen VOR dem Schluessel darf kein Namensbestandteil eines laengeren
    // Schluessels sein (z.B. verhindert das "mode" in "motor_mode" zu matchen,
    // wenn direkt davor ein Buchstabe/Ziffer/_ steht statt eines Trennzeichens).
    bool boundaryOk = (pos == 0) || !(isalnum((unsigned char)body[pos-1]) || body[pos-1]=='_');
    int afterKey = pos + k.length();
    int colon = afterKey;
    while (colon < (int)body.length() && isspace((unsigned char)body[colon])) colon++;
    if (boundaryOk && colon < (int)body.length() && body[colon] == ':') {
      valueStart = colon + 1;
      while (valueStart < (int)body.length() && isspace((unsigned char)body[valueStart])) valueStart++;
      return true;
    }
    searchFrom = pos + 1; // Kandidat verworfen, weitersuchen (z.B. war es Teil eines laengeren Keys)
  }
}
static bool jsonGetInt(const String& body, const char* key, int& out) {
  int vs;
  if (!jsonFindKey(body, key, vs)) return false;
  out = body.substring(vs).toInt();
  return true;
}
static bool jsonGetStr(const String& body, const char* key, char* out, size_t maxlen) {
  int vs;
  if (!jsonFindKey(body, key, vs)) return false;
  if (vs >= (int)body.length() || body[vs] != '"') return false;
  vs++; // öffnendes Anführungszeichen überspringen
  int end = body.indexOf('"', vs);
  if (end < 0) return false;
  String val = body.substring(vs, end);
  strncpy(out, val.c_str(), maxlen - 1);
  out[maxlen - 1] = '\0';
  return true;
}

// JSON-Sonderzeichen in Ausgabewerten escapen (SSID, Passwort, Geraetename
// werden sonst direkt konkateniert - ein Anfuehrungszeichen oder Backslash
// darin erzeugt sonst ungueltiges JSON, das der Browser-Parser ablehnt).
static String jsonEscape(const char* s) {
  String out;
  for (const char* p = s; *p; ++p) {
    switch (*p) {
      case '"':  out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n";  break;
      case '\r': out += "\\r";  break;
      case '\t': out += "\\t";  break;
      default:
        if ((uint8_t)*p < 0x20) { /* sonstige Steuerzeichen ueberspringen */ }
        else out += *p;
    }
  }
  return out;
}


// ── POST /api/config ─────────────────────────────────────────────────────
// Schreibt Settings, WiFi und S.Port Poll-IDs.
// Body: JSON mit beliebigen der folgenden Felder (alle optional):
//   settings: { modul_adr, mkan_adr0, mkan_adr1,
//               portb_role, portb_baud, portc_role, portc_baud }
//               (portb_mode/portc_mode aus Sicherungen bis
//               v0.02 werden umgerechnet, portc_gps aus v0.01: 1 -> GPS)
//   wifi:     { ssid, pass, ip, device }
//   sport:    { poll_id0, poll_id1 }  (Hex-String, z.B. "A1")
void WebServerManager::handleApiConfigPost() {
  if (!server.hasArg("plain")) { sendErr(server); return; }
  const String& body = server.arg("plain");
  bool changed = false;
  int  v;

  // Settings
  if (jsonGetInt(body, "modul_adr",  v)) { config.modul_adress               = constrain(v,0,20);   changed=true; }
  // Die unabhaengigen MKan-Gruppenadressen - jede fuer sich auf 0-255
  // begrenzt (255=Gruppe deaktiviert), wie auch im CRSF-Parametermenue
  // (siehe crsfWriteParam() in ESP32_Sound_Mini_S3.ino). Duerfen sich
  // unterscheiden oder gleich sein - hier keine Reihenfolge/Eindeutigkeit
  // erzwungen (siehe Kommentar in config.h/EK_Gruppen_Adresse).
  if (jsonGetInt(body, "mkan_adr0", v)) { config.EK_Gruppen_Adresse[0]       = constrain(v,0,255);  changed=true; }
  if (jsonGetInt(body, "mkan_adr1", v)) { config.EK_Gruppen_Adresse[1]       = constrain(v,0,255);  changed=true; }
  // Port B / Port C - wirkt erst nach einem Neustart
  // (siehe setup() in ESP32_Sound_Mini_S3.ino, PortB_Role_boot/
  // PortC_Role_boot). Anders als im CRSF/Lua-Menue (1-Byte-
  // Wertebereich, siehe dort) ist die Baudrate hier ueber JSON wirklich
  // frei eingebbar, kein Snapping auf eine feste Liste.
  if (jsonGetInt(body, "portb_role", v)) { config.PortB_Role = uartRoleClamp(v); changed=true;
    Serial.printf("[API] Port B Rolle -> %s (wirkt erst nach Neustart)\n", uartRoleName(config.PortB_Role)); }
  else if (jsonGetInt(body, "portb_mode", v)) { config.PortB_Role = uartRoleFromSoundMiniLegacy(v); changed=true; }
  // v0.03: UART_BAUD_AUTO = "Auto" (GPS sucht die Baudrate selbst)
  if (jsonGetInt(body, "portb_baud", v)) { config.PortB_Baud = (uint32_t)v == UART_BAUD_AUTO ? UART_BAUD_AUTO : (uint32_t)constrain(v,300,2000000); changed=true; }
  if (jsonGetInt(body, "portc_role", v)) { config.PortC_Role = uartRoleClamp(v); changed=true;
    Serial.printf("[API] Port C Rolle -> %s (wirkt erst nach Neustart)\n", uartRoleName(config.PortC_Role)); }
  else if (jsonGetInt(body, "portc_mode", v)) { config.PortC_Role = uartRoleFromSoundMiniLegacy(v); changed=true; }
  else if (jsonGetInt(body, "portc_gps", v)) { config.PortC_Role = v ? UROLE_GPS : UROLE_OFF;
    config.PortC_Baud = uartRoleDefaultBaud(UROLE_GPS); changed=true; }
  if (jsonGetInt(body, "portc_baud", v)) { config.PortC_Baud = (uint32_t)v == UART_BAUD_AUTO ? UART_BAUD_AUTO : (uint32_t)constrain(v,300,2000000); changed=true; }

  // WiFi
  { char tmp[64];
    if (jsonGetStr(body, "ssid",   config.WiFi_SSID,     sizeof(config.WiFi_SSID)))     changed=true;
    if (jsonGetStr(body, "pass",   config.WiFi_Password, sizeof(config.WiFi_Password))) changed=true;
    if (jsonGetStr(body, "ip",     config.WiFi_IP,       sizeof(config.WiFi_IP)))       changed=true;
    if (jsonGetStr(body, "device", config.Device_Name,   sizeof(config.Device_Name)))   changed=true;
    (void)tmp;
  }
  // WLAN-Failsafe-Einstellungen (der manuelle "WLAN jetzt"-Schalter laeuft
  // NICHT hierueber, sondern ueber /api/wifi_enable).
  if (jsonGetInt(body, "wifi_auto_enable",  v)) { config.WifiAutoEnable     = constrain(v,0,1) ? true : false; changed=true; }
  if (jsonGetInt(body, "wifi_auto_timeout", v)) { config.WifiAutoTimeoutSec = (uint16_t)constrain(v,5,240);    changed=true; }
  // "WLAN dauerhaft an" (siehe config.h) - rein persistierte Einstellung wie
  // 175/176 (Auto-Failsafe) oder portb_role/portc_role oben: wirkt erst ab
  // dem naechsten Bootvorgang, KEIN sofortiges enableAP() hier. Bewusst so
  // (seit v7.15) - ein WLAN-Start zur Laufzeit ist historisch die
  // fehleranfaelligste Operation in diesem Projekt (Heap-Fragmentierung,
  // siehe SDCardInit()-Kommentar in ESP32_Sound_Mini_S3.ino); ein Aufruf aus
  // diesem HTTP-Handler heraus ist dafuer unnoetiges zusaetzliches Risiko,
  // da der AP durch den Default "an" beim Booten ohnehin schon laeuft.
  if (jsonGetInt(body, "wifi_always_on", v)) {
      config.WifiAlwaysOn = constrain(v,0,1) ? true : false;
      changed = true;
  }

  // v0.14: Funk, wirkt nach Neustart
  if (jsonGetInt(body, "funk_mode", v)) { config.FunkMode = (uint8_t)constrain(v,0,2); changed=true; }
  if (jsonGetInt(body, "funk_id",   v)) { config.Funk.id     = (uint8_t)constrain(v,1,255); changed=true; }
  if (jsonGetInt(body, "funk_ch",   v)) { config.Funk.ch     = (uint8_t)constrain(v,1,13);  changed=true; }
  if (jsonGetInt(body, "funk_pwr",  v)) { config.Funk.pwr    = (uint8_t)constrain(v,2,20);  changed=true; }
  if (jsonGetInt(body, "funk_rate", v)) { config.Funk.rateMs = (uint8_t)constrain(v,0,50);  changed=true; }
  if (jsonGetInt(body, "funk_back", v)) { config.Funk.back   = (v != 0);                    changed=true; }
  funkConfigClamp(config.Funk);

  // S.Port Poll-IDs (Hex-String "A1" → uint8_t 0xA1)
  { char tmp[8];
    if (jsonGetStr(body, "poll_id0", tmp, sizeof(tmp)))
      { config.sport_poll_id[0]=(uint8_t)strtol(tmp,nullptr,16); changed=true; }
    if (jsonGetStr(body, "poll_id1", tmp, sizeof(tmp)))
      { config.sport_poll_id[1]=(uint8_t)strtol(tmp,nullptr,16); changed=true; }
  }
  // v0.18: Zellen-Quelle (Index 0..7, RC_Common sportSourceOptions())
  if (jsonGetInt(body, "sport_src", v)) { config.sport_src = sportSourceClamp(v); changed=true; }

  // v7.16: nur noch markDirty() statt eines sofortigen, blockierenden
  // saveConfigForce() hier im HTTP-Handler - der eigentliche NVS-Schreib-
  // vorgang passiert jetzt ausschliesslich ueber die debounced Pruefung in
  // loop() (ESP32_Sound_Mini_S3.ino), die zusaetzlich einen SD-Aktivitaets-
  // Cooldown beachtet (siehe sdActivityCooldownActive()). Aendert nichts an
  // der Persistenz (spaetestens ~500ms-3.5s spaeter gespeichert), reduziert
  // aber das Risiko eines Brownouts, wenn kurz zuvor auf die SD-Karte
  // geschrieben wurde.
  if (changed) { markDirty(); }
  sendOk(server);
}

// ── GET /api/config ───────────────────────────────────────────────────────
// Alle Konfigurationswerte als JSON.
// Felder: motor{}, sounds[], settings{}, sport{}, wifi{}, version
// Eigene Funktion (nicht Teil von handleApiConfig()), damit derselbe JSON-
// String an mehreren Stellen genutzt werden kann.
String WebServerManager::buildConfigJson() {
  String j = "{";

  // Motor (Sound 0)
  j += "\"motor\":{";
  j += "\"source\":"     + String(config.Source_Start_Sound[0]) + ",";
  j += "\"speed_src\":"  + String(config.Source_Speed_Sound_0)  + ",";
  j += "\"vol\":"        + String(config.Volumen_Sound[0])       + ",";
  j += "\"mode\":"       + String(config.throttle_mode)          + ",";
  j += "\"toggle\":"     + String(config.engine_on_toggle)       + ",";
  j += "\"rpm_min\":"    + String(config.Min_Speed_Sound_0)      + ",";
  j += "\"rpm_max\":"    + String(config.Max_Speed_Sound_0)      + ",";
  j += "\"shutdown_s\":" + String(config.shutdowndelay)          + ",";
  j += "\"ramp\":"       + String(config.throttle_ramp)          + ",";
  j += "\"deadband\":"   + String(config.throttle_dead_band)     + "},";

  // Sounds 1-4, deckt RCSOUND_NUM_SLOTS-1 vollstaendig ab
  j += "\"sounds\":[";
  for (int i = 1; i < RCSOUND_NUM_SLOTS; i++) {
    if (i > 1) j += ",";
    j += "{\"id\":"     + String(i)                            + ",";
    j += "\"source\":"  + String(config.Source_Start_Sound[i]) + ",";
    j += "\"vol\":"     + String(config.Volumen_Sound[i])       + ",";
    j += "\"mode\":"    + String(config.Mode_Sound[i])          + "}";
  }
  j += "],";

  // Einstellungen
  j += "\"settings\":{";
  j += "\"portb_role\":" + String(config.PortB_Role) + ",";
  j += "\"portb_baud\":" + String(config.PortB_Baud) + ",";
  // Rollenliste + Standard-Baudraten aus RC_Common (uart_roles.h), Index in
  // beiden Listen == Rollennummer, gilt fuer Port B und C.
  j += "\"portb_options\":\"" + String(uartRoleOptions()) + "\",";
  j += "\"portb_baud_defaults\":[";
  for (uint8_t i = 0; i < UROLE_COUNT; i++) {
    if (i > 0) j += ",";
    j += String(uartRoleDefaultBaud(i));
  }
  j += "],";
  j += "\"portc_role\":" + String(config.PortC_Role) + ",";
  j += "\"portc_baud\":" + String(config.PortC_Baud) + ",";
  j += "\"portc_dup\":"  + String(PortC_Duplicate_boot ? 1 : 0) + ",";
  j += "\"portc_present\":" + String(HAS_PORT_C ? 1 : 0) + ",";   // v0.09: C3 ohne Port C
  // Sound-Speicher (Flash): Zustand und Platz.
  j += "\"storage_active\":\""  + String(soundStoreName()) + "\",";
  j += "\"storage_ready\":"   + String(soundStoreReady() ? 1 : 0) + ",";
  j += "\"storage_total\":"   + String((double)soundStoreTotalBytes(), 0) + ",";
  j += "\"storage_used\":"    + String((double)soundStoreUsedBytes(), 0) + ",";
  j += "\"modul_adr\":"  + String(config.modul_adress)            + ",";
  // Die MKan-Gruppenadressen (auch ueber das CRSF-Parametermenue am Sender
  // einstellbar).
  j += "\"mkan_adr0\":"  + String(config.EK_Gruppen_Adresse[0])   + ",";
  j += "\"mkan_adr1\":"  + String(config.EK_Gruppen_Adresse[1])   + "},";

  // S.Port Poll-IDs
  char p0[4], p1[4];
  snprintf(p0, sizeof(p0), "%02X", config.sport_poll_id[0]);
  snprintf(p1, sizeof(p1), "%02X", config.sport_poll_id[1]);
  j += "\"sport\":{\"poll_id0\":\"" + String(p0) + "\",\"poll_id1\":\"" + String(p1) + "\",\"sport_src\":" + String(config.sport_src) + "},";

  // WiFi
  j += "\"wifi\":{";
  j += "\"pass\":\""   + jsonEscape(config.WiFi_Password) + "\",";
  j += "\"ssid\":\""   + jsonEscape(config.WiFi_SSID)     + "\",";
  j += "\"ip\":\""     + jsonEscape(config.WiFi_IP)     + "\",";
  j += "\"device\":\"" + jsonEscape(config.Device_Name) + "\",";
  // WLAN-Failsafe-Einstellungen (persistiert) - der aktuelle Live-Zustand
  // (gerade an/aus, RC-Signal da/weg) steht bewusst NICHT hier, sondern in
  // /api/debug (haeufiger abgefragt, siehe handleApiDebug()).
  j += "\"auto_enable\":"  + String(config.WifiAutoEnable ? 1 : 0)   + ",";
  j += "\"auto_timeout\":" + String(config.WifiAutoTimeoutSec)      + ",";
  j += "\"always_on\":"    + String(config.WifiAlwaysOn ? 1 : 0)    + "},";

  // v0.12: Sound-Zuordnung (Datei je Platz), wird beim Import ueber
  // /api/soundmap wieder eingespielt
  j += "\"sound_files\":{";
  for (int i = 0; i < SND_FILE_SLOTS; i++) {
    if (i) j += ",";
    j += "\"" + soundMapSlotKey(i) + "\":\"" + jsonEscape(config.Sound_File[i]) + "\"";
  }
  j += "},";

  // v0.14: Funk (mode = gespeichert, boot = beim Start aktiv)
  j += "\"funk\":{\"mode\":" + String(config.FunkMode) + ",\"boot\":" + String(FunkMode_boot);
  j += ",\"id\":" + String(config.Funk.id) + ",\"ch\":" + String(config.Funk.ch);
  j += ",\"pwr\":" + String(config.Funk.pwr) + ",\"rate\":" + String(config.Funk.rateMs);
  j += ",\"back\":" + String(config.Funk.back ? 1 : 0) + "},";
  j += "\"version\":\"" + String(versionString) + "\"";
  j += "}";
  return j;
}

void WebServerManager::handleApiConfig() {
  sendJson(server, buildConfigJson());
}

// ── POST /api/soundupload?name=...[&slot=...] ─────────────────────────────
// Sound-WAV-Dateien direkt per WLAN in den Sound-Speicher hochladen.
// v0.12: die Datei behaelt ihren Namen (die Weboberflaeche ersetzt vorher
// Umlaute und Leerzeichen); erlaubt sind nur A-Z a-z 0-9 _ - und ".wav"
// (soundNameOk(strict), kein beliebiges Schreiben ins Dateisystem). Mit
// slot=loop|shut|start|1..N wird die Datei danach gleich diesem Platz
// zugeordnet (Tabs Motor/Sounds). Alle Plaetze, die die Datei schon
// benutzen, werden vorher angehalten (soundMapCloseUsers()) und die
// Motor-Plaetze danach neu geladen.
static bool isValidSoundUploadName(const String& name) {
  return soundNameOk(name.c_str(), true);
}

// ── v7.11: Datei-Deskriptoren waehrend Upload/Loeschen voruebergehend freigeben
// Der ESP32 erlaubt nur max_files gleichzeitig offene Dateien auf der SD-Karte
// (vfs_fat, Standardwert 5 - siehe SDCardInit() im .ino, wo ausfuehrlich steht,
// warum dieser Wert NICHT erhoeht werden darf: max_files=15 hat in v7.07..v7.10
// reproduzierbar den WLAN-Start zerstoert).
// Von diesen 5 Deskriptoren sind 3 permanent durch die Motor-Dateien
// (loop/shut/start.wav) belegt - LoadFiles() oeffnet sie EINMAL beim Boot und
// schliesst sie nie wieder, auch wenn der Motor gar nicht laeuft. Zusammen mit
// jedem gerade aktiven Sound1-4 blieb fuer den Upload oft kein einziger
// Deskriptor mehr uebrig -> soundFS().open() scheiterte mit "no free file descriptors"
// und es traf je nach zufaellig gerade offenen Sounds mal Slot 1, mal 3, mal 8.
// Loesung ohne jeden zusaetzlichen Speicherbedarf: die NICHT gerade
// abspielenden Motor-Handles fuer die Dauer des Uploads schliessen und danach
// wieder laden. Ein aktuell abspielender Motor-Sound wird bewusst in Ruhe
// gelassen (Playing-Abfrage) - im Normalfall laeuft er ohnehin nicht, weil der
// AP per Failsafe nur ohne gueltiges RC-Signal hochkommt.
// WICHTIG: UnLoadWavFile()/LoadWavFile() nehmen den (nicht rekursiven)
// SD-Mutex selbst - beide Funktionen duerfen deshalb NUR AUSSERHALB eines
// eigenen sdMutexTake()/sdMutexGive()-Fensters aufgerufen werden (sonst
// Deadlock), genau wie beim Ziel-Sound in den Aufrufern weiter unten.
static XT_Wav_Class* const kMotorSounds[3] = { &Sound_loop, &Sound_shut, &Sound_start };

// Schliesst die ungenutzten Motor-Handles; "except" (der Sound, den der
// Aufrufer ohnehin selbst schliesst/laedt) wird uebersprungen.
// Rueckgabe: Bitmaske der tatsaechlich geschlossenen Handles fuer restore...().
// v7.12: deckt jetzt NICHT nur die 3 Motor-Dateien ab, sondern auch die 4
// Sound-Slots. Grund: handleSound() im .ino schliesst das Handle eines Slots
// erst, wenn dessen Quelle wieder AUS geht UND die Wiedergabe beendet ist -
// ein Slot, dessen Quelle dauerhaft anliegt (z.B. Quelle "immer an", oder ein
// Schalter, der angeschaltet stehen bleibt), belegt seinen Deskriptor also
// dauerhaft weiter, obwohl gar nichts mehr zu hoeren ist. Genau diese Slots
// haben den knappen Vorrat zusaetzlich zu den Motor-Dateien aufgebraucht.
// Bit 0-2 = Motor (loop/shut/start), Bit 3-6 = Sounds[1..4].
static uint32_t releaseIdleSoundHandles(XT_Wav_Class* except) {
  uint32_t mask = 0;
  for (uint8_t i = 0; i < 3; i++) {
    XT_Wav_Class* s = kMotorSounds[i];
    if (s == except)  continue;  // behandelt der Aufrufer selbst
    if (s->Playing)   continue;  // laeuft gerade - Handle in Ruhe lassen
    if (!s->WavFile)  continue;  // war gar nicht offen - siehe WICHTIG unten
    s->UnLoadWavFile();
    mask |= (1ul << i);
  }
  for (uint8_t n = 1; n <= RCSOUND_NUM_SOUNDS; n++) {
    XT_Wav_Class* s = Sounds[n];
    if (s == nullptr) continue;
    if (s == except)  continue;
    if (s->Playing)   continue;  // laufende Wiedergabe nicht unterbrechen
    if (!s->WavFile)  continue;  // war gar nicht offen - siehe WICHTIG unten
    s->UnLoadWavFile();
    mask |= (1ul << (n + 2));
  }
  return mask;
}

// Gegenstueck: laedt GENAU die Handles wieder, die oben geschlossen wurden.
// WICHTIG: Die Maske darf ausschliesslich Handles enthalten, die vorher
// tatsaechlich offen waren (deshalb die WavFile-Abfrage oben). Wuerde hier ein
// Slot geladen, der vorher zu war, haette der Upload am Ende MEHR offene
// Dateien hinterlassen als vorher - bei nur 5 verfuegbaren Deskriptoren waere
// das sofort der naechste "no free file descriptors"-Fehler, und zwar als
// Dauerzustand.
static void restoreSoundHandles(uint32_t mask) {
  for (uint8_t i = 0; i < 3; i++)
    if (mask & (1ul << i)) kMotorSounds[i]->LoadWavFile();
  for (uint8_t n = 1; n <= RCSOUND_NUM_SOUNDS; n++)
    if ((mask & (1ul << (n + 2))) && Sounds[n]) Sounds[n]->LoadWavFile();
}

// ── v7.12: Diagnose fuer fehlgeschlagene Sound-Uploads ───────────────────
// Bei einem gescheiterten Upload stand bisher nur ein Fehlercode in der
// Weboberflaeche ("sd_write"), im Serial-Log aber nichts Verwertbares. Diese
// Zeile macht die drei plausiblen Ursachen auf einen Blick unterscheidbar:
//   - Karte voll          -> frei(Bytes) sehr klein bzw. < Dateigroesse
//   - Deskriptor-Engpass  -> motor=<Maske> zeigt, wieviele Handles frei waren
//   - Speicher/sonstiges  -> heap
static void logSdUploadFail(const char* name, const char* err,
                            uint32_t motorMask, uint32_t bytesSoFar) {
  uint64_t total = 0, used = 0;
  // Liefert 0, wenn der Sound-Speicher nicht verfuegbar ist - auch das ist
  // eine verwertbare Aussage.
  total = soundStoreTotalBytes();
  used  = soundStoreUsedBytes();
  Serial.printf("[Upload] FEHLER %s bei /%s | geschrieben=%u B | "
                "Speicher: %llu frei von %llu B (Bibliothek belegt %llu B) | freigegebene Handles=0x%08X | Heap=%u\n",
                err, name, (unsigned)bytesSoFar,
                (unsigned long long)(total > used ? total - used : 0),
                (unsigned long long)total,
                (unsigned long long)soundStoreLibUsedBytes(), motorMask,
                (unsigned)ESP.getFreeHeap());
}

// Zustand waehrend eines laufenden Uploads (ein Upload zur Zeit - der ESP32-
// WebServer bearbeitet Requests ohnehin nacheinander, nicht parallel).
static File   uploadFile;
static bool   uploadMutexHeld = false;
static bool   uploadFailed    = false;
static String uploadErrCode;
static uint32_t uploadBytes   = 0;
// v7.11: Bitmaske der fuer die Dauer des Uploads freigegebenen Motor-Handles
// (siehe releaseIdleSoundHandles()) - am Ende wieder herzustellen.
static uint32_t uploadMotorMask = 0;
// v0.17: WAV-Kopf pruefen, BEVOR die alte Datei geloescht wird. Die ersten
// WAV_CHECK_HDR Bytes werden gepuffert; erst wenn sie geprueft sind, wird
// die alte Datei entfernt und die neue geoeffnet (uploadCheckAndOpen()). Faellt
// die Pruefung durch, bleibt die alte Datei unveraendert.
static uint8_t uploadHdr[WAV_CHECK_HDR];
static size_t  uploadHdrLen    = 0;
static bool    uploadHdrDone   = false;
static bool    uploadTargetOpen = false;   // alte Datei entfernt, neue angelegt

// v0.17: WAV-Kopf in uploadHdr pruefen; wenn gut, alte Datei entfernen,
// neue anlegen und den gepufferten Anfang schreiben. total = Dateigroesse,
// wenn der Upload schon zu Ende ist (sonst 0). false = Fehler (uploadFailed
// gesetzt). Laeuft mit gehaltenem Mutex (seit UPLOAD_FILE_START).
static bool uploadCheckAndOpen(const String& name, uint32_t total) {
  uploadHdrDone = true;
  const char* err = wavCheckHeader(uploadHdr, uploadHdrLen, total);
  if (err) {
    uploadFailed = true; uploadErrCode = err;
    Serial.printf("[Upload] /%s abgelehnt: %s\n", name.c_str(), err);
    return false;
  }
  soundFS().remove("/" + name);
  if (soundFS().exists("/" + name)) {
    // Datei liess sich trotz Schliessversuch nicht entfernen - lieber
    // sauber mit Fehler abbrechen als stillschweigend an die alte Datei
    // anzuhaengen. Haeufigste Ursache auf SD: FAT-Attribut
    // "schreibgeschuetzt" (Abhilfe am PC: attrib -r X:\*.wav).
    uploadFailed = true; uploadErrCode = "sd_locked";
    logSdUploadFail(name.c_str(), "sd_locked (Datei schreibgeschuetzt?)", uploadMotorMask, 0);
    return false;
  }
  uploadTargetOpen = true;
  uploadFile = soundFS().open("/" + name, FILE_WRITE);
  if (!uploadFile) {
    uploadFailed = true; uploadErrCode = "sd_write";
    logSdUploadFail(name.c_str(), "sd_write (open fehlgeschlagen)", uploadMotorMask, 0);
    return false;
  }
  Serial.printf("[SD-Upload] Start: /%s\n", name.c_str());
  size_t w = uploadFile.write(uploadHdr, uploadHdrLen);
  uploadBytes += w;
  if (w != uploadHdrLen) {
    uploadFailed = true; uploadErrCode = "sd_write";
    logSdUploadFail(name.c_str(), "sd_write (Teilschreibvorgang)", uploadMotorMask, uploadBytes);
    return false;
  }
  return true;
}

// Eigentlicher Upload-Callback: wird vom ESP32-WebServer fuer JEDES Haeppchen
// der multipart/form-data-Uebertragung erneut aufgerufen (upload.status
// durchlaeuft START -> mehrfach WRITE -> END, oder ABORTED bei Abbruch). Die
// Datei wird dabei haeppchenweise direkt auf die SD-Karte geschrieben, NIE
// komplett im RAM gepuffert (WAV-Dateien koennen mehrere hundert KB gross
// sein - das wuerde den ~300 KB Heap des ESP32 sonst leicht sprengen).
// Der SD-Mutex wird schon bei START genommen und erst bei END/ABORTED wieder
// freigegeben - also fuer die GESAMTE Upload-Dauer, nicht nur pro Haeppchen -
// sonst koennte die Sound-Wiedergabe mitten in eine gerade unvollstaendige
// Datei hineinlesen.
void WebServerManager::handleApiSoundUploadData() {
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    uploadFailed = false; uploadErrCode = ""; uploadBytes = 0; uploadMutexHeld = false;
    uploadMotorMask = 0;

    String name = server.arg("name");
    if (!isValidSoundUploadName(name)) {
      uploadFailed = true; uploadErrCode = "bad_name";
      return;
    }

    // v7.09 Bugfix: ist die Datei GERADE aktiv (z.B. Sound im Loop-Modus
    // waehrend er laeuft, oder eine der drei Motor-Dateien - deren Handle ist
    // seit LoadFiles() beim Boot ohnehin dauerhaft offen), haelt die Audio-
    // Engine ihr WavFile-Handle noch offen. FILE_WRITE haengt bei der
    // Arduino-SD-Bibliothek an eine bereits vorhandene Datei AN statt sie zu
    // ueberschreiben (O_APPEND); das anschliessende soundFS().remove() sollte das
    // verhindern, schlaegt aber auf eine noch geoeffnete Datei haeufig fehl -
    // und der Rueckgabewert wurde bisher NICHT geprueft. Ergebnis: der
    // Upload haengte sich stillschweigend HINTEN an die alte Datei an, statt
    // sie zu ersetzen (meldete trotzdem "ok", die Datei begann aber
    // weiterhin mit dem alten Sound) - Ursache fuer "Sound X laesst sich
    // nicht ueberschreiben", waehrend andere, gerade nicht aktive Slots
    // problemlos funktionierten.
    // Fix: das Sound-Objekt hier VORHER aktiv schliessen, UND den Erfolg von
    // soundFS().remove() pruefen statt ihn zu ignorieren.
    // WICHTIG: UnLoadWavFile()/LoadWavFile() nehmen den SD-Mutex JEWEILS
    // SELBST (siehe XT_I2S_Audio.cpp) - er ist NICHT rekursiv, ein Aufruf
    // waehrend wir ihn selbst schon halten wuerde also sofort blockieren
    // (Deadlock). Deshalb hier schliessen, BEVOR wir unten sdMutexTake()
    // fuer den eigentlichen Schreibvorgang nehmen.
    // v0.12: alle Plaetze, die diese Datei benutzen (Sound-Zuordnung),
    // anhalten und schliessen.
    soundMapCloseUsers(name.c_str());
    // v7.11: zusaetzlich die ungenutzten Motor-Handles freigeben, damit fuer
    // soundFS().open() unten garantiert ein Deskriptor frei ist (siehe
    // releaseIdleSoundHandles()). Muss - wie das Schliessen des Ziel-Sounds
    // direkt darueber - VOR sdMutexTake() passieren (Deadlock-Gefahr).
    uint32_t motorMask = releaseIdleSoundHandles(nullptr);

    if (!sdMutexTake(3000)) {
      uploadFailed = true; uploadErrCode = "sd_busy";
      logSdUploadFail(name.c_str(), "sd_busy", motorMask, 0);
      soundMapReloadUsers(name.c_str()); // vorherigen Zustand wiederherstellen
      restoreSoundHandles(motorMask);
      return;
    }
    uploadMutexHeld = true;
    uploadMotorMask   = motorMask;

    // v0.17: Alte Datei erst entfernen, wenn der WAV-Kopf geprueft ist
    // (uploadCheckAndOpen() beim ersten Schreiben).
    uploadHdrLen = 0; uploadHdrDone = false; uploadTargetOpen = false;

  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (uploadFailed) return; // vorheriger Fehler - Rest verwerfen
    const uint8_t* buf = upload.buf;
    size_t n = upload.currentSize;
    if (!uploadHdrDone) {
      // v0.17: Dateianfang sammeln, bis WAV_CHECK_HDR Bytes da sind
      size_t take = WAV_CHECK_HDR - uploadHdrLen;
      if (take > n) take = n;
      memcpy(uploadHdr + uploadHdrLen, buf, take);
      uploadHdrLen += take; buf += take; n -= take;
      if (uploadHdrLen < WAV_CHECK_HDR) return;   // noch zu wenig - naechstes Haeppchen
      if (!uploadCheckAndOpen(server.arg("name"), 0)) return;
    }
    if (!uploadFile || n == 0) return;
    size_t written = uploadFile.write(buf, n);
    uploadBytes += written;
    if (written != n) {
      uploadFailed = true; uploadErrCode = "sd_write"; // z.B. SD-Karte voll
      // Teilschreibvorgang - typischstes Zeichen fuer eine volle Karte.
      logSdUploadFail(server.arg("name").c_str(), "sd_write (Teilschreibvorgang)",
                      uploadMotorMask, uploadBytes);
    }

  } else if (upload.status == UPLOAD_FILE_END || upload.status == UPLOAD_FILE_ABORTED) {
    if (upload.status == UPLOAD_FILE_ABORTED) { uploadFailed = true; uploadErrCode = "aborted"; }
    // v0.17: kleine Datei (unter WAV_CHECK_HDR Bytes) - jetzt pruefen
    if (!uploadFailed && !uploadHdrDone) uploadCheckAndOpen(server.arg("name"), (uint32_t)uploadHdrLen);
    if (uploadFile) uploadFile.close();
    if (uploadFailed && uploadTargetOpen) {
      // Unvollstaendige/fehlerhafte Datei nicht im Speicher stehen lassen.
      // v0.17: nur wenn die neue Datei schon angelegt war - bei einem
      // abgelehnten WAV-Kopf bleibt die alte Datei unveraendert.
      String name = server.arg("name");
      if (isValidSoundUploadName(name)) soundFS().remove("/" + name);
    } else if (!uploadFailed) {
      Serial.printf("[SD-Upload] Fertig: %u Bytes\n", (unsigned)uploadBytes);
    }
    uint32_t      motorMask = uploadMotorMask;
    uploadMotorMask   = 0;
    if (uploadMutexHeld) { sdMutexGive(); uploadMutexHeld = false; }
    // Ab hier halten wir den SD-Mutex NICHT mehr - LoadWavFile() darf ihn
    // jetzt gefahrlos selbst nehmen (siehe Kommentar oben bei UPLOAD_FILE_START).
    // Erfolg: laedt den Sound mit dem NEUEN Inhalt neu - sonst bliebe er bis
    // zum naechsten Trigger (Sound1-4) bzw. bis zum naechsten Reboot
    // (Motor-Loop/Shut/Start, die sonst nie neu geladen werden) stumm.
    // Fehler/Abbruch: die Datei wurde oben geloescht, LoadWavFile() schlaegt
    // dann korrekt fehl und setzt FileOK=false (kein Sound mehr auf diesem
    // Slot, bis ein neuer Upload klappt).
    String upName = server.arg("name");
    if (isValidSoundUploadName(upName)) {
      // v0.12: Tabs Motor/Sounds laden mit slot=... hoch -> gleich zuordnen
      int slot = soundMapSlotFromKey(server.arg("slot"));
      if (!uploadFailed && slot >= 0) soundMapSet(slot, upName.c_str());
      soundMapReloadUsers(upName.c_str());
    }
    // v7.11: die fuer den Upload freigegebenen Motor-Handles wieder oeffnen.
    restoreSoundHandles(motorMask);
    // v7.16: Cooldown fuer den naechsten Config-Save starten (siehe
    // markSdActivity()/SD_SAVE_COOLDOWN_MS oben) - unabhaengig davon, ob der
    // Upload erfolgreich war oder abgebrochen wurde, es wurde in jedem Fall
    // gerade auf die SD-Karte geschrieben.
    markSdActivity();
  }
}

// Wird einmal aufgerufen, NACHDEM der Upload-Callback oben fertig ist -
// schickt nur noch die JSON-Antwort anhand des in uploadFailed/uploadBytes
// gemerkten Ergebnisses.
void WebServerManager::handleApiSoundUpload() {
  String name = server.arg("name");
  if (!isValidSoundUploadName(name)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad_name\"}");
    return;
  }
  if (uploadFailed) {
    server.send(200, "application/json", "{\"ok\":false,\"error\":\"" + uploadErrCode + "\"}");
    return;
  }
  sendJson(server, "{\"ok\":true,\"file\":\"" + name + "\",\"size\":" + String(uploadBytes) + "}");
}

// ── GET /api/soundfiles ───────────────────────────────────────────────────
// v0.12: je Platz (loop, shut, start, 1-N) die zugeordnete Datei, ob sie im
// Sound-Speicher liegt und wie gross sie ist - fuer die Tabs Motor/Sounds.
// Liest ueber stat() (oeffnet keine Datei, braucht keinen Mutex).
void WebServerManager::handleApiSoundFiles() {
  String j = "{\"ok\":true,\"slots\":{";
  for (int i = 0; i < SND_FILE_SLOTS; i++) {
    const char* f = config.Sound_File[i];
    uint32_t size = 0;
    bool exists = soundFileSize(f, size);
    if (i) j += ",";
    j += "\"" + soundMapSlotKey(i) + "\":{\"file\":\"" + jsonEscape(f) + "\",\"exists\":" +
         String(exists ? "true" : "false") + ",\"size\":" + String(size) + "}";
  }
  j += "}}";
  sendJson(server, j);
}

// ── GET /api/soundlib ─────────────────────────────────────────────────────
// v0.12: alle WAV-Dateien im Sound-Speicher, die Zuordnung je Platz und der
// Speicherplatz - fuer den Web-Tab "Speicher".
void WebServerManager::handleApiSoundLib() {
  static SoundFileInfo files[SND_LIST_MAX];
  int n = soundListFiles(files, SND_LIST_MAX);
  String j = "{\"ok\":true,\"maxlen\":" + String((unsigned)SND_NAME_MAX_BASE) +
             ",\"store\":\"" + String(soundStoreName()) + "\"" +
             ",\"total\":" + String((double)soundStoreTotalBytes(), 0) +
             ",\"used\":"  + String((double)soundStoreUsedBytes(), 0) +
             ",\"more\":" + String(n >= SND_LIST_MAX ? "true" : "false") + ",\"files\":[";
  for (int i = 0; i < n; i++) {
    if (i) j += ",";
    j += "{\"name\":\"" + jsonEscape(files[i].name) + "\",\"size\":" + String(files[i].size) + "}";
  }
  j += "],\"slots\":[";
  for (int i = 0; i < SND_FILE_SLOTS; i++) {
    if (i) j += ",";
    j += "{\"key\":\"" + soundMapSlotKey(i) + "\",\"label\":\"" + soundMapSlotLabel(i) +
         "\",\"file\":\"" + jsonEscape(config.Sound_File[i]) + "\"}";
  }
  j += "]}";
  sendJson(server, j);
}

// ── POST /api/soundmap  {"slot":"loop"|"shut"|"start"|"1"..,"file":"name.wav"|""}
// v0.12: Platz neu belegen. Die Datei muss nicht vorhanden sein (Import einer
// Sicherung vor dem Hochladen der Sounds); "" = Platz leer.
void WebServerManager::handleApiSoundMap() {
  if (!server.hasArg("plain")) { sendErr(server); return; }
  const String& body = server.arg("plain");
  char key[8] = "", file[SND_FILE_LEN] = "";
  if (!jsonGetStr(body, "slot", key, sizeof(key))) { sendErr(server); return; }
  int slot = soundMapSlotFromKey(key);
  int vs;
  if (slot < 0 || !jsonFindKey(body, "file", vs)) { sendErr(server); return; }
  jsonGetStr(body, "file", file, sizeof(file));   // "" -> Platz leer
  if (!soundMapSet(slot, file)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad_name\"}");
    return;
  }
  sendOk(server);
}

// ── POST /api/sounddelete?name=... ───────────────────────────────────────
// Loescht gezielt eine einzelne Sound-Datei von der SD-Karte (Teil der
// Datei-Verwaltung im Webinterface) - dieselbe Namenspruefung wie beim
// Upload (isValidSoundUploadName()), kein beliebiges Loeschen moeglich. Ein
// geloeschter Sound spielt beim naechsten Aufruf einfach nichts mehr ab
// (OpenWavFile() schlaegt fehl, FileOK bleibt false, siehe XT_I2S_Audio.cpp) -
// kein Absturz, keine Sonderbehandlung an anderer Stelle noetig.
void WebServerManager::handleApiSoundDelete() {
  String name = server.arg("name");
  if (!soundNameOk(name.c_str(), false)) {   // v0.12: jede WAV-Datei im Sound-Speicher
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad_name\"}");
    return;
  }

  // v0.17: Loeschschutz. Liegt die Datei noch auf einem Platz, wird sie nur
  // mit force=1 geloescht (Web: "Plaetze leeren und loeschen"). Sonst kommt
  // in_use mit den Plaetzen zurueck, die dann still waeren.
  if (server.arg("force") != "1") {
    String used;
    for (int i = 0; i < SND_FILE_SLOTS; i++)
      if (config.Sound_File[i][0] && strcasecmp(config.Sound_File[i], name.c_str()) == 0) {
        if (used.length()) used += ", ";
        used += soundMapSlotLabel(i);
      }
    if (used.length()) {
      server.send(409, "application/json",
                  "{\"ok\":false,\"error\":\"in_use\",\"used\":\"" + jsonEscape(used.c_str()) + "\"}");
      return;
    }
  }

  // v7.09: wie beim Upload erst das evtl. gerade laufende Sound-Objekt
  // schliessen (siehe soundObjectFor()) - sonst schlaegt das Loeschen eines
  // aktiv im Loop-Modus abgespielten Sounds (offenes Datei-Handle) unnoetig
  // fehl. Muss VOR dem eigenen sdMutexTake() passieren, da UnLoadWavFile()/
  // LoadWavFile() den (nicht rekursiven) SD-Mutex selbst nehmen - sonst
  // Deadlock.
  soundMapCloseUsers(name.c_str());   // v0.12: alle Plaetze mit dieser Datei
  // v7.11: wie beim Upload zusaetzlich die ungenutzten Motor-Handles
  // freigeben (siehe releaseIdleSoundHandles()) - ebenfalls VOR dem eigenen
  // sdMutexTake(), da UnLoadWavFile()/LoadWavFile() den Mutex selbst nehmen.
  uint32_t motorMask = releaseIdleSoundHandles(nullptr);

  if (!sdMutexTake(3000)) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"sd_busy\"}");
    soundMapReloadUsers(name.c_str()); // vorherigen Zustand wiederherstellen
    restoreSoundHandles(motorMask);
    return;
  }
  bool existed = soundFS().exists("/" + name);
  bool ok = !existed || soundFS().remove("/" + name);
  sdMutexGive();

  // Mutex ist jetzt frei - LoadWavFile() darf ihn gefahrlos selbst nehmen.
  // Erfolgreich geloescht: OpenWavFile() findet die Datei nicht mehr und
  // setzt FileOK=false. Loeschen fehlgeschlagen: die alte Datei besteht
  // weiter, also neu laden statt stumm zu bleiben.
  // v0.12: geloescht -> die Plaetze mit dieser Datei werden leer;
  // fehlgeschlagen -> alte Datei besteht weiter, Motor-Plaetze neu laden.
  if (ok) soundMapClearUsers(name.c_str());
  else    soundMapReloadUsers(name.c_str());
  restoreSoundHandles(motorMask);
  // v7.16: siehe Kommentar bei markSdActivity() - gilt fuer Loeschen genauso
  // wie fuer Upload.
  markSdActivity();

  if (ok) {
    sendJson(server, "{\"ok\":true,\"file\":\"" + name + "\",\"existed\":" + String(existed ? "true" : "false") + "}");
  } else {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"sd_delete\"}");
  }
}

// ── POST /api/wifi_enable  {"on":true/false} ─────────────────────────────
// Manueller WLAN-Schalter (Web-Tab "WiFi", entspricht Lua-Feld 174) -
// schaltet enableAP()/disableAP() (siehe weiter oben, kurz nach begin())
// sofort, OHNE die Konfiguration zu aendern oder das Modul neu zu starten.
// Bildet nur den aktuellen Laufzeit-Zustand ab - das Boot-Verhalten
// (BOOT-Taste, siehe pins.h) bleibt unberuehrt.
void WebServerManager::handleApiWifiEnable() {
  bool on = false;
  if (server.hasArg("plain")) {
    const String& body = server.arg("plain");
    on = body.indexOf("\"on\":true") >= 0 || body.indexOf("\"on\": true") >= 0 || body.indexOf("\"on\":1") >= 0;
  }
  if (on) {
    enableAP();
    sendJson(server, "{\"ok\":true,\"active\":true}");
  } else {
    // Antwort ZUERST senden und explizit flushen, DANACH erst den AP
    // abschalten - sonst wuerde die eigene HTTP-Antwort evtl. nicht mehr
    // ankommen, weil die Verbindung, ueber die sie laeuft, mitten im Senden
    // wegfaellt (dieselbe Reihenfolge wie beim Neustart nach einem OTA-
    // Update, siehe RC_Common/web_common.cpp).
    sendJson(server, "{\"ok\":true,\"active\":false}");
    server.client().flush();
    delay(200);
    disableAP();
  }
}

// ── GET /api/debug ────────────────────────────────────────────────────────
// Live-Daten: BUS-Kanäle, WAV-Status, S.Port.
// v0.07: haengt alle Dateien unter "dir" als {"n":Pfad,"s":Bytes} an "j" an
// (eine Unterordner-Ebene, z. B. /backup, max. 32 Eintraege). Nur innerhalb
// eines sdMutexTake()-Fensters aufrufen.
static void appendFsFiles(String& j, const String& dir, uint8_t depth, uint8_t& count) {
  File d = soundFS().open(dir);
  if (!d || !d.isDirectory()) return;
  File f = d.openNextFile();
  while (f && count < 32) {
    String path = String(f.path());
    if (f.isDirectory()) {
      if (depth == 0) { f.close(); appendFsFiles(j, path, 1, count); }
      else f.close();
    } else {
      if (count) j += ",";
      j += "{\"n\":\"" + jsonEscape(path.c_str()) + "\",\"s\":" + String((uint32_t)f.size()) + "}";
      count++;
      f.close();
    }
    f = d.openNextFile();
  }
  if (f) f.close();
  d.close();
}

void WebServerManager::handleApiDebug() {
  String j = "{";

  // BUS-Kanäle 1-16
  j += "\"channels\":[";
  for (int i = 0; i < 16; i++) { if (i) j += ","; j += String(channel_output[i]); }
  j += "],";

  // WAV-Dateistatus - v0.07: ob die Datei im Flash liegt (und wie gross),
  // nicht mehr FileOK. FileOK ist nur true, solange der Sound GEOEFFNET ist,
  // und Sound 1-4 werden erst beim Ausloesen geoeffnet - die Liste zeigte
  // deshalb "fehlt", obwohl die Datei vorhanden war.
  // Dazu "fsfiles": ALLE Dateien im Flash (Sounds, Backups, evtl. Reste),
  // damit sichtbar ist, was den Platz belegt.
  // v0.12: je Platz die zugeordnete Datei ("Sound 2: Horn.wav")
  bool haveFs = sdMutexTake(1000);
  j += "\"wav\":[";
  for (int i = 0; i < SND_FILE_SLOTS; i++) {
    const char* f = config.Sound_File[i];
    uint32_t size = 0;
    bool exists = soundFileSize(f, size);
    if (i) j += ",";
    j += "{\"n\":\"" + soundMapSlotLabel(i) + ": " + (f[0] ? jsonEscape(f) : String("(leer)")) +
         "\",\"e\":" + String(exists ? 1 : 0) + ",\"s\":" + String(size) + "}";
  }
  j += "],";
  j += "\"fsfiles\":[";
  if (haveFs) {
    uint8_t count = 0;
    appendFsFiles(j, "/", 0, count);
  }
  j += "],";
  if (haveFs) sdMutexGive();

  // v0.06: Speicherbelegung (Bytes), Anzeige im Tab Debug
  MemInfo m = memInfoRead();
  j += "\"mem\":{";
  j += "\"app_used\":"   + String(m.appUsed)   + ",";
  j += "\"app_size\":"   + String(m.appSize)   + ",";
  j += "\"fs_used\":"    + String(m.fsUsed)    + ",";
  j += "\"fs_size\":"    + String(m.fsSize)    + ",";
  j += "\"heap_free\":"  + String(m.heapFree)  + ",";
  j += "\"heap_min\":"   + String(m.heapMin)   + ",";
  j += "\"heap_size\":"  + String(m.heapSize)  + ",";
  j += "\"psram_free\":" + String(m.psramFree) + ",";
  j += "\"psram_size\":" + String(m.psramSize) + "},";

  // S.Port Live-Daten
  // Der AKTIVE (Boot-)Wert, nicht der evtl. schon geaenderte, aber noch
  // nicht neu gestartete config.PortB_Role.
  j += "\"portb_role\":" + String(PortB_Role_boot) + ",";
  j += "\"portc_role\":" + String(PortC_Role_boot) + ",";
  j += "\"sport_active\":" + String(sportLipoIsActive() ? "true" : "false") + ",";
  j += "\"sport\":{";
  j += "\"total_v\":"  + String(sportGetTotalVoltage(), 2)      + ",";
  j += "\"min_cell\":" + String(sportGetMinCell(), 3)           + ",";
  j += "\"cells\":"    + String(sportGetTotalCells())           + ",";
  j += "\"soc\":"      + String(sportCalcSoC(sportGetMinCell()))+ ",";
  // Diagnose-Zaehler (Learning aus ESP32-GPS-Telemetry): machen sichtbar,
  // OB ueberhaupt Bytes/Polls/CRC-gueltige Frames ankommen, statt nur
  // online/offline zu zeigen.
  j += "\"raw_bytes\":"    + String(sportGetRawBytesRx())      + ",";
  j += "\"polls_sent\":"   + String(sportGetPollsSent())       + ",";
  j += "\"valid_frames\":" + String(sportGetValidFrames())     + ",";
  j += "\"crc_errors\":"   + String(sportGetCrcErrors())       + ",";
  j += "\"no_response\":"  + String(sportGetNoResponseCount()) + ",";
  char lastPollHex[5];
  snprintf(lastPollHex, sizeof(lastPollHex), "0x%02X", sportGetLastPollId());
  j += "\"last_poll_id\":\"" + String(lastPollHex) + "\",";
  j += "\"packs\":[";
  for (uint8_t i = 0; i < 2; i++) {
    if (i) j += ",";
    j += "{\"online\":"  + String(lipoSensor[i].online ? "true" : "false") + ",";
    j += "\"cells\":"    + String(lipoSensor[i].cellCount)      + ",";
    j += "\"total\":"    + String(lipoSensor[i].totalVoltage, 2)+ ",";
    j += "\"min\":"      + String(lipoSensor[i].minCell, 3)     + ",";
    j += "\"cv\":[";
    for (uint8_t c = 0; c < 6; c++) {
      if (c) j += ",";
      j += String(lipoSensor[i].cellVoltage[c], 3);
    }
    j += "]}";
  }
  j += "]}";

  // GPS-Status (Rolle GPS auf Port B oder C)
  j += ",\"gps\":{";
  j += "\"active\":" + String(gpsIsActive() ? 1 : 0) + ",";
  j += "\"speed\":"  + String(gpsGetSpeedKmh(), 1) + ",";
  j += "\"sats\":"   + String(gpsGetSatellites())  + ",";
  j += "\"fix\":"    + String(gpsHasFix() ? 1 : 0)  + ",";
  j += "\"baud\":"   + String(gpsGetBaud()) + ",";               // v0.03: Baudrate "Auto"
  j += "\"auto\":"   + String(gpsBaudAuto() ? 1 : 0) + ",";
  j += "\"locked\":" + String(gpsBaudLocked() ? 1 : 0) + ",";
  j += "\"pinConflict\":" + String(gpsPinConflict ? 1 : 0);
  j += "}";

  // CRSF-Diagnosezaehler (nur relevant bei RC-System==4, aber immer gefuellt)
  j += ",\"crsf_diag\":{";
  j += "\"raw_bytes\":"     + String(crsf.getRawBytesRx())  + ",";
  j += "\"valid_frames\":"  + String(crsf.getValidFrames()) + ",";
  j += "\"crc_errors\":"    + String(crsf.getCrcErrors())   + ",";
  j += "\"device_pings\":"  + String(crsf.getDevicePings()) + ",";
  j += "\"param_reads\":"   + String(crsf.getParamReads())  + ",";
  j += "\"param_writes\":"  + String(crsf.getParamWrites());
  j += "}";

  // WLAN-Live-Status - AP gerade aktiv? RC-Signal gerade da? (fuer die
  // Karte "WLAN jetzt" im Web-Tab "WiFi", siehe renderWifiLiveStatus()).
  j += ",\"wifi\":{";
  j += "\"active\":" + String(WebServerManager::isApActive() ? "true" : "false") + ",";
  j += "\"bus_ok\":" + String(BUS_OK ? "true" : "false");
  j += "}";

  j += "}";
  sendJson(server, j);
}

// ── POST /api/sound ───────────────────────────────────────────────────────
// Sound-Test:      {"id":1,"test":true}
// Config schreiben: {"id":1,"source":70,"vol":100,"mode":0}
// Motor (id=0):    {"id":0,"speed_src":1,"motor_mode":0,"rpm_min":100,...}
void WebServerManager::handleApiSound() {
  if (!server.hasArg("plain")) { sendErr(server); return; }
  const String& body = server.arg("plain");

  int id = -1;
  // Grenze ist RCSOUND_NUM_SLOTS-1 (25 Sounds insgesamt, Index 0 = Motor).
  if (!jsonGetInt(body, "id", id) || id < 0 || id > RCSOUND_NUM_SLOTS - 1) { sendErr(server); return; }

  bool changed = false;
  int  v;

  if (body.indexOf("\"test\":true") >= 0) Sound_on_web[id] = true;

  // Ein Rohwert, den einTyp() (ESP32_Sound_Mini_S3.ino) nicht als gueltig erkennt
  // (z.B. aus einer alten Konfigurationsdatei mit einem inzwischen
  // entfallenen Wertebereich), wird auf 999 (Deaktiviert) zurueckgesetzt -
  // siehe isValidEinSource(). Greift auch bei jedem Konfigurations-Import.
  if (jsonGetInt(body, "source", v)) {
    if (!isValidEinSource(v)) {
      Serial.printf("[API] Sound %d: ungueltiger Quellwert %d abgelehnt -> auf Deaktiviert (999) gesetzt.\n", id, v);
      v = 999;
    }
    config.Source_Start_Sound[id] = v;                    changed = true;
  }
  if (jsonGetInt(body, "vol",    v)) { config.Volumen_Sound[id]       = constrain(v,0,200);  changed = true; }
  if (jsonGetInt(body, "mode",   v)) { config.Mode_Sound[id]          = constrain(v,0,2);    changed = true; }

  if (id == 0) {  // Motor-Parameter
    if (jsonGetInt(body, "speed_src",  v)) { config.Source_Speed_Sound_0  = v;                     changed = true; }
    if (jsonGetInt(body, "motor_mode", v)) { config.throttle_mode          = constrain(v,0,1);     changed = true; }
    if (jsonGetInt(body, "toggle",     v)) { config.engine_on_toggle       = constrain(v,0,1);     changed = true; }
    if (jsonGetInt(body, "rpm_min",    v)) { config.Min_Speed_Sound_0      = constrain(v,0,200);   changed = true; }
    if (jsonGetInt(body, "rpm_max",    v)) { config.Max_Speed_Sound_0      = constrain(v,100,600); changed = true; }
    if (jsonGetInt(body, "shutdown_s", v)) { config.shutdowndelay          = constrain(v,0,60);    changed = true; }
    if (jsonGetInt(body, "ramp",       v)) { config.throttle_ramp          = constrain(v,0,50);    changed = true; }
    if (jsonGetInt(body, "deadband",   v)) { config.throttle_dead_band     = constrain(v,0,50);    changed = true; }
  }

  if (changed) markDirty();
  sendOk(server);
}

// ── Haupt-Request-Handler ────────────────────────────────────────────────
// Alle GET-Requests landen hier (onNotFound + on("/"))
void WebServerManager::handleRequest() {
  const String uri = server.uri();

  // ── Navigation ────────────────────────────────────────────────────────
  if (uri == "/next" || server.hasArg("next"))      { Menu++; }
  if (uri == "/back" || server.hasArg("back"))      { Menu--; }
  if (server.hasArg("menu"))  { Menu = server.arg("menu").toInt(); }
  // Menu kommt roh aus ?menu=... - safeMenu begrenzt ihn auf einen gueltigen
  // Index in Sound_on_web[] (Groesse RCSOUND_NUM_SLOTS), BEVOR er hier
  // benutzt wird, damit ein beliebiger Client-Wert nicht ausserhalb des
  // Arrays schreiben kann.
  uint8_t safeMenu = (uint8_t)constrain(Menu, 0, RCSOUND_NUM_SLOTS - 1);
  if (uri == "/Sound/on")  { Sound_on_web[safeMenu] = true; }
  // v7.16: kein sofortiges saveConfigForce() mehr hier (siehe Kommentar bei
  // handleApiConfigPost()) - nur noch markDirty(), der eigentliche Schreib-
  // vorgang laeuft ueber die debounced+cooldown-geschuetzte Pruefung in
  // loop().
  if (uri == "/save")      { markDirty(); }

  // safeMenu ist bereits oben bei "/Sound/on" berechnet (siehe dort) und
  // wird fuer die Array-Zugriffe unten (Volumen_Sound[safeMenu] etc.)
  // verwendet - NICHT das unbegrenzte Menu selbst, das ausserhalb der
  // Arrays liegen koennte (Speicherkorruption bei z.B. "?menu=99&...").

  // ── Numerische Parameter (alle via /?KEY=VAL& ) ───────────────────────
  // Dieselben Grenzen wie in handleApiSound()/handleApiConfigPost() - anders
  // als die moderne /api/*-Route liefen diese Legacy-Parameter sonst
  // ungeprueft per toInt() (ungueltige Quellen oder negative Lautstaerken
  // waeren moeglich).
  // WebServer.h: server.arg("KEY") liefert den Wert, server.hasArg() prüft Existenz
  if (server.hasArg("VolumenSound"))         { config.Volumen_Sound[safeMenu]      = constrain(server.arg("VolumenSound").toInt(),0,200);      markDirty(); }
  if (server.hasArg("Drehzahlmin"))          { config.Min_Speed_Sound_0            = constrain(server.arg("Drehzahlmin").toInt(),0,200);       markDirty(); }
  if (server.hasArg("Drehzahlmax"))          { config.Max_Speed_Sound_0            = constrain(server.arg("Drehzahlmax").toInt(),100,600);     markDirty(); }
  if (server.hasArg("shutdowndelay"))        { config.shutdowndelay                = constrain(server.arg("shutdowndelay").toInt(),0,60);      markDirty(); }
  if (server.hasArg("MotorMODE"))            { config.throttle_mode                = constrain(server.arg("MotorMODE").toInt(),0,1);           markDirty(); }
  if (server.hasArg("MotorOnToggle"))        { config.engine_on_toggle             = constrain(server.arg("MotorOnToggle").toInt(),0,1);       markDirty(); }
  if (server.hasArg("SoundON"))              { config.Source_Start_Sound[safeMenu] = server.arg("SoundON").toInt();                            markDirty(); }
  if (server.hasArg("SoundSPEED"))           { config.Source_Speed_Sound_0         = server.arg("SoundSPEED").toInt();                         markDirty(); }
  if (server.hasArg("MODULADRESSE"))         { config.modul_adress                 = constrain(server.arg("MODULADRESSE").toInt(),0,20);       markDirty(); }
  if (server.hasArg("SportPollID0"))         { config.sport_poll_id[0]             = (uint8_t)strtol(server.arg("SportPollID0").c_str(), nullptr, 16); markDirty(); }
  if (server.hasArg("SportPollID1"))         { config.sport_poll_id[1]             = (uint8_t)strtol(server.arg("SportPollID1").c_str(), nullptr, 16); markDirty(); }
  if (server.hasArg("SoundMODE"))            { config.Mode_Sound[safeMenu]         = constrain(server.arg("SoundMODE").toInt(),0,2);           markDirty(); }
  if (server.hasArg("ThrottleRamp"))         { config.throttle_ramp                = constrain(server.arg("ThrottleRamp").toInt(),0,50);       markDirty(); }
  if (server.hasArg("ThrottleDeadBand"))     { config.throttle_dead_band           = constrain(server.arg("ThrottleDeadBand").toInt(),0,50);   markDirty(); }

  // ── String-Parameter (URL-dekodiert) ─────────────────────────────────
  if (server.hasArg("WiFi_SSID")) {
    valueString = urlDecode(server.arg("WiFi_SSID"));
    strncpy(config.WiFi_SSID, valueString.c_str(), sizeof(config.WiFi_SSID)-1);
    config.WiFi_SSID[sizeof(config.WiFi_SSID)-1] = '\0'; markDirty();
  }
  if (server.hasArg("WiFi_Password")) {
    valueString = urlDecode(server.arg("WiFi_Password"));
    strncpy(config.WiFi_Password, valueString.c_str(), sizeof(config.WiFi_Password)-1);
    config.WiFi_Password[sizeof(config.WiFi_Password)-1] = '\0'; markDirty();
  }
  if (server.hasArg("WiFi_IP")) {
    valueString = urlDecode(server.arg("WiFi_IP"));
    strncpy(config.WiFi_IP, valueString.c_str(), sizeof(config.WiFi_IP)-1);
    config.WiFi_IP[sizeof(config.WiFi_IP)-1] = '\0'; markDirty();
  }
  if (server.hasArg("Device_Name")) {
    valueString = urlDecode(server.arg("Device_Name"));
    strncpy(config.Device_Name, valueString.c_str(), sizeof(config.Device_Name)-1);
    config.Device_Name[sizeof(config.Device_Name)-1] = '\0'; markDirty();
  }

  Menu = constrain(Menu, 0, 12);

  // HTML direkt aus Flash senden – 0 Bytes RAM, sofortiger TTFB
  server.send_P(200, "text/html", RCSOUND_HTML);
}

// ── HTML-Seitenaufbau ────────────────────────────────────────────────────
