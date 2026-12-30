// web_common.cpp - RC_Common, siehe web_common.h
#ifdef ARDUINO
#include "web_common.h"
#include "uart_roles.h"
#include "rc_common.h"
#include <Update.h>
#include <esp_ota_ops.h>
#include "leak_sensor.h"
#include "rc_restart.h"

static WebServer* otaServer = nullptr;
static void (*otaBeforeRestart)() = nullptr;

// ── OTA ──────────────────────────────────────────────────────────────────
// Die Datei wird ueber die Arduino-"Update"-Bibliothek in das gerade
// INAKTIVE OTA-Segment geschrieben (ota_0/ota_1). Die laufende Firmware
// bleibt unangetastet: schlaegt der Upload fehl oder bricht ab, startet das
// Modul einfach mit der bisherigen Firmware. Zwei-Handler-Muster des ESP32
// WebServers: otaData() laeuft mehrfach waehrend des Uploads, otaDone()
// einmal danach fuer die Antwort.
static bool     otaFailed  = false;
static String   otaErrCode;
static uint32_t otaBytes   = 0;
static bool     otaStarted = false;

static void otaData() {
    HTTPUpload& upload = otaServer->upload();
    if (upload.status == UPLOAD_FILE_START) {
        otaFailed = false; otaErrCode = ""; otaBytes = 0; otaStarted = false;
        Serial.printf("[OTA] Start: %s\n", upload.filename.c_str());
        // Groesse vorab unbekannt (multipart): bis zum Segmentende schreiben,
        // Vollstaendigkeit prueft Update.end().
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) { otaFailed = true; otaErrCode = "update_begin"; return; }
        otaStarted = true;
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (otaFailed || !otaStarted) return;
        // Jede ESP32-Firmware beginnt mit dem Magic-Byte 0xE9: faengt eine
        // falsche Datei (WAV, JSON, Komplett-Image ab 0x0) frueh ab.
        if (otaBytes == 0 && upload.currentSize > 0 && upload.buf[0] != 0xE9) {
            otaFailed = true; otaErrCode = "bad_file"; return;
        }
        size_t written = Update.write(upload.buf, upload.currentSize);
        otaBytes += written;
        if (written != upload.currentSize) { otaFailed = true; otaErrCode = "flash_write"; }
    } else if (upload.status == UPLOAD_FILE_END || upload.status == UPLOAD_FILE_ABORTED) {
        if (upload.status == UPLOAD_FILE_ABORTED) { otaFailed = true; otaErrCode = "aborted"; }
        if (otaStarted) {
            if (otaFailed) Update.abort();
            else if (!Update.end(true)) { otaFailed = true; otaErrCode = "update_end"; }
            else Serial.printf("[OTA] Fertig: %u Bytes\n", (unsigned)otaBytes);
        }
    }
}

// Antwort per flush() hinausschicken und kurz warten, damit sie den Browser
// erreicht, bevor der Neustart die WLAN-Verbindung abbricht.
static void otaDone() {
    otaServer->sendHeader("Cache-Control", "no-cache");
    if (otaFailed) {
        otaServer->send(200, "application/json", "{\"ok\":false,\"error\":\"" + otaErrCode + "\"}");
        return;
    }
    otaServer->send(200, "application/json", "{\"ok\":true,\"size\":" + String(otaBytes) + "}");
    otaServer->client().flush();
    if (otaBeforeRestart) otaBeforeRestart();
    delay(400);
    rcRestartNow();   // 1.15.0: speichern, leise, WLAN bleibt an (rc_restart.h)
}

// ── Gemeinsames JavaScript ───────────────────────────────────────────────
static const char RC_COMMON_JS[] PROGMEM = R"JS(
function rcErrText(c){
  var m={update_begin:'Update konnte nicht starten (Partition ohne OTA?)',
    bad_file:'Keine Firmware-Datei (.bin fuer OTA, nicht das Komplett-Image)',
    flash_write:'Schreiben in den Flash fehlgeschlagen',aborted:'Upload abgebrochen',
    update_end:'Datei unvollstaendig oder beschaedigt',
    no_fs:'Kein Flash-Speicher (Partitionsschema mit SPIFFS waehlen)',bad_data:'Keine gueltige Konfiguration',
    too_big:'Konfiguration zu gross',write:'Schreiben in den Flash fehlgeschlagen',
    bad_name:'Ungueltiger Dateiname',not_found:'Backup nicht gefunden',offline:'Modul nicht erreichbar',
    no_undo:'Keine R\u00fcckhol-Kopie vorhanden',busy:'Reset l\u00e4uft bereits'};
  return m[c]||c||'unbekannter Fehler';
}
function rcFillSelect(sel,options,value){
  if(!sel)return;
  sel.innerHTML='';
  options.split(';').forEach(function(t,i){var o=document.createElement('option');o.value=i;o.textContent=t;sel.appendChild(o);});
  if(value!==undefined&&value!==null)sel.value=String(value);
}
// 1.6.0: S.Port Physical ID als Dropdown, value = Poll-Byte (Zahl)
function rcFillSportId(sel,poll){
  if(!sel)return;
  sel.innerHTML='';
  RC_SPORT_IDS.split(';').forEach(function(t,i){var o=document.createElement('option');o.value=RC_SPORT_POLL[i];o.textContent=t;sel.appendChild(o);});
  if(poll!==undefined&&poll!==null)sel.value=String(poll);
}
function rcRoleName(r){return RC_ROLES.split(';')[r]||RC_ROLES.split(';')[0];}
function rcRoleDefaultBaud(r){return RC_ROLE_BAUD[r]||0;}
// Baudraten-Dropdown: Werte aus RC_BAUD_VALUES (Eintrag 0 = "Auto"), ein
// eigener Wert ausserhalb der Liste bleibt als zusaetzlicher Eintrag erhalten
function rcFillBaud(sel,cur){
  if(!sel)return;
  sel.innerHTML='';
  var names=RC_BAUDS.split(';');
  RC_BAUD_VALUES.forEach(function(v,i){var o=document.createElement('option');o.value=v;o.textContent=names[i];sel.appendChild(o);});
  if(cur!==undefined&&cur!==null&&RC_BAUD_VALUES.indexOf(+cur)<0){var o=document.createElement('option');o.value=cur;o.textContent=cur;sel.appendChild(o);}
  if(cur!==undefined&&cur!==null)sel.value=String(cur);
}
function rcBaudName(v){var i=RC_BAUD_VALUES.indexOf(+v);return i>=0?RC_BAUDS.split(';')[i]:String(v);}
// 1.9.3: S.Port komplett fuer die Debug-Seiten aller Module. Liefern Zeilen
// [Bezeichnung, Wert-HTML]; jede Seite stellt sie in ihrem eigenen Stil dar.
// b = sportBusJson(), sc = sportScanJson()
function rcSportBusRows(b){
  var L=[];if(!b)return L;
  if(b.gps)L.push(['GPS',b.gps.lat+', '+b.gps.lon+(b.gps.alt!==undefined?' &middot; '+b.gps.alt+' m':'')+(b.gps.kmh!==undefined?' &middot; '+b.gps.kmh+' km/h':'')+(b.gps.crs!==undefined?' &middot; '+b.gps.crs+'&deg;':'')]);
  if(b.sats!==undefined)L.push(['GPS Satelliten',b.sats+(b.gps?'':' (noch keine Position)')]);
  if(b.alt!==undefined)L.push(['Vario H&ouml;he',b.alt+' m']);
  if(b.vs!==undefined)L.push(['Vario Steigen',b.vs+' m/s']);
  if(b.vfas!==undefined)L.push(['FAS Spannung',b.vfas+' V']);
  if(b.curr!==undefined)L.push(['FAS Strom',b.curr+' A']);
  if(b.fuel!==undefined)L.push(['Tank',b.fuel+' %']);
  if(b.rpm!==undefined)L.push(['Drehzahl',b.rpm+' U/min']);
  if(b.t1!==undefined)L.push(['Temperatur 1',b.t1+' &deg;C']);
  if(b.t2!==undefined)L.push(['Temperatur 2',b.t2+' &deg;C']);
  if(b.air!==undefined)L.push(['Fahrt',b.air+' km/h']);
  return L;
}
function rcSportScanRows(sc){
  var L=[];if(!sc||!sc.ids)return L;
  sc.ids.forEach(function(e){
    var st=e.age<3000?'<span style="color:#3fb950">aktiv</span>':'<span style="color:#d29922">vor '+Math.round(e.age/1000)+' s</span>';
    L.push(['ID '+e.id+' (0x'+e.poll+')',st+', '+e.frames+' Antworten<br><span style="font-family:monospace;font-size:11px;opacity:.7">'+
      e.d.map(function(d){return 'Data-ID 0x'+d[0]+' &times;'+d[1]+' = 0x'+d[2];}).join('<br>')+'</span>']);
  });
  return L;
}
// before (optional): laeuft nach der Bestaetigung vor dem Upload und darf
// ein Promise liefern, z. B. ein automatisches Backup (rcBackupSnapshot).
// 1.8.0: o.text = Zusatz im Sperr-Hinweis (z. B. 'Sound ist angehalten.').
// Waehrend des Uploads sperrt ein Hinweis die ganze Seite und alle anderen
// Anfragen der Seite ruhen (der Webserver des Moduls beantwortet dann nichts
// anderes). Nach Erfolg "Update erfolgreich", die Seite laedt nach 15 s neu.
// Ein Komplett-Image (merged.bin, groesser als der App-Bereich) wird vorher
// abgewiesen.
var rcOtaBusy=false;
(function(){
  var f=window.fetch;
  if(f)window.fetch=function(u,o){return rcOtaBusy?Promise.reject(new Error('ota')):f.apply(this,arguments);};
  var op=XMLHttpRequest.prototype.open,sd=XMLHttpRequest.prototype.send;
  XMLHttpRequest.prototype.open=function(m,u){this._rcOta=String(u).indexOf('/api/otaupdate')>=0;return op.apply(this,arguments);};
  XMLHttpRequest.prototype.send=function(){if(rcOtaBusy&&!this._rcOta){var x=this;setTimeout(function(){if(x.onerror)x.onerror();},0);return;}return sd.apply(this,arguments);};
})();
function rcOtaLock(on,text,btn){
  var el=document.getElementById('rc-ota-lock');
  if(!el){
    el=document.createElement('div');el.id='rc-ota-lock';
    el.style.cssText='display:none;position:fixed;top:0;left:0;right:0;bottom:0;z-index:9999;background:rgba(0,0,0,.75);color:#fff;align-items:center;justify-content:center;text-align:center;padding:20px;font-family:sans-serif';
    el.innerHTML='<div style="max-width:420px"><div style="font-size:20px;font-weight:bold;margin-bottom:10px">Firmware-Update l&auml;uft</div>'+
      '<div data-o="t" style="margin-bottom:14px"></div><button type="button" data-o="b" style="display:none;padding:8px 16px;font-size:15px" onclick="location.reload()">Seite neu laden</button></div>';
    document.body.appendChild(el);
  }
  el.style.display=on?'flex':'none';
  if(text)el.querySelector('[data-o="t"]').textContent=text;
  el.querySelector('[data-o="b"]').style.display=btn?'':'none';
}
function rcOtaUpload(file,statusEl,fileInput,onDone,before,o){
  if(!file)return;
  o=o||{};
  if(/merged/i.test(file.name)||(typeof RC_OTA_MAX!=='undefined'&&RC_OTA_MAX>0&&file.size>RC_OTA_MAX)){
    alert('Diese Datei ist das Komplett-Image ('+(file.size/1048576).toFixed(2)+' MB). Für das Update per WLAN bitte die Firmware-Datei nehmen: <chip>-app.bin (Web-Flasher/Release) bzw. <Name>.ino.bin.');
    if(fileInput)fileInput.value='';return;
  }
  if(!confirm('Firmware-Update mit "'+file.name+'" starten? Waehrend des '+
      'Uploads die Spannungsversorgung des Moduls NICHT unterbrechen '+
      '- moeglichst ueber ESC/Akku bestromt, nicht nur ueber USB. '+
      'Das Modul startet danach automatisch neu.')){ if(fileInput)fileInput.value=''; return; }
  var st=function(t){ if(statusEl)statusEl.textContent=t; };
  if(fileInput)fileInput.value='';
  var go=function(){
    rcOtaBusy=true;
    rcOtaLock(true,'Bitte warten und nichts anklicken.'+(o.text?' '+o.text:''),false);
    var lost=setTimeout(function(){if(rcOtaBusy)rcOtaLock(true,'Keine Antwort mehr. Neu mit dem WLAN des Moduls verbinden und die Seite neu laden.',true);},120000);
    rcOtaSend(file,st,function(ok,err){
      clearTimeout(lost);
      if(ok){rcOtaLock(true,'Update erfolgreich. Das Modul startet neu, die Seite lädt neu, sobald es wieder antwortet.',true);rcWaitBack(function(b){if(b)location.reload();else rcOtaLock(true,'Keine Antwort. Neu mit dem WLAN des Moduls verbinden und die Seite neu laden.',true);},60);}
      else if(err==='lost'){rcOtaLock(true,'Verbindung unterbrochen. Das Update war evtl. trotzdem erfolgreich: neu mit dem WLAN des Moduls verbinden und die Seite neu laden.',true);}
      else {rcOtaBusy=false;rcOtaLock(false);}
      if(onDone&&err!=='lost')onDone(ok,err);
    });
  };
  if(before){ st('Einstellungen sichern …'); Promise.resolve().then(before).then(go,go); }
  else go();
}
function rcOtaSend(file,st,onDone){
  st('Hochladen … (0%)');
  var fd=new FormData(); fd.append('file',file,file.name);
  var x=new XMLHttpRequest();
  x.open('POST','/api/otaupdate',true);
  x.upload.onprogress=function(e){ if(e.lengthComputable) st('Hochladen … ('+Math.round(e.loaded/e.total*100)+'%)'); };
  x.onload=function(){
    var d=null; try{ d=JSON.parse(x.responseText); }catch(e){}
    if(d&&d.ok){ st('Update erfolgreich ('+d.size+' Bytes) – Modul startet neu …'); if(onDone)onDone(true); }
    else { st('Fehler: '+rcErrText(d?d.error:'')); if(onDone)onDone(false,d?d.error:''); }
  };
  // Kann auch heissen: Update erfolgreich, Modul startet schon neu
  x.onerror=function(){ st('Verbindung unterbrochen – Update war evtl. trotzdem erfolgreich (neu verbinden und pruefen).'); if(onDone)onDone(false,'lost'); };
  x.send(fd);
}
// Einstellungs-Backups im Flash (config_backup.cpp, /api/backup/*). Den
// Inhalt liefert das Projekt (dieselben Daten wie beim Export als Datei).
function rcBackupReq(method,url,body){
  var o={method:method};
  if(body!==undefined){o.body=body;o.headers={'Content-Type':'application/json'};}
  return fetch(url,o).then(function(r){return r.json();}).catch(function(){return {ok:false,error:'offline'};});
}
function rcBackupWhen(){
  var d=new Date(),p=function(n){return (n<10?'0':'')+n;};
  return d.getFullYear()+p(d.getMonth()+1)+p(d.getDate())+'-'+p(d.getHours())+p(d.getMinutes());
}
function rcBackupList(){return rcBackupReq('GET','/api/backup/list');}
function rcBackupSave(data,auto){
  return rcBackupReq('POST','/api/backup/save?when='+rcBackupWhen()+(auto?'&auto=1':''),JSON.stringify(data));
}
function rcBackupGet(name){
  return fetch('/api/backup/get?file='+encodeURIComponent(name)).then(function(r){return r.json();})
    .then(function(d){return d&&d.ok===false?null:d;}).catch(function(){return null;});
}
function rcBackupDelete(name){return rcBackupReq('POST','/api/backup/delete?file='+encodeURIComponent(name));}
// Automatisches Backup vor Import/Firmware-Update. collect liefert die
// Konfiguration (oder ein Promise darauf); ein Fehler haelt nichts auf.
function rcBackupSnapshot(collect){
  return Promise.resolve().then(collect).then(function(d){return d?rcBackupSave(d,true):null;}).catch(function(){return null;});
}
// Anzeigename: "21.10.2026 21:05 · Nr. 12 (automatisch) · 3.4 kB"
function rcBackupLabel(f){
  var m=/^cfg-(\d{4})-(\d{4})(\d{2})(\d{2})-(\d{2})(\d{2})/.exec(f.name)||[];
  var t=m[2]&&m[2]!=='0000'?m[4]+'.'+m[3]+'.'+m[2]+' '+m[5]+':'+m[6]+' · ':'';
  return t+'Nr. '+(+m[1]||'?')+(f.auto?' (automatisch)':'')+' · '+(f.size/1024).toFixed(1)+' kB';
}
// Backups neuestes zuerst in ein <select> fuellen, liefert die Anzahl
function rcBackupFill(sel,files){
  if(!sel)return 0;
  sel.innerHTML='';
  (files||[]).slice().sort(function(a,b){return a.name<b.name?1:-1;}).forEach(function(f){
    var o=document.createElement('option');o.value=f.name;o.textContent=rcBackupLabel(f);sel.appendChild(o);
  });
  return sel.options.length;
}
// 1.7.0: Werkseinstellung (factory_reset.h). el = leeres <div>, o = {items:
// ['Ausgaenge ...',...], keep:'Platine, Flash-Backups', btn:'Klasse rot',
// btn2:'Klasse normal', pass:'WLAN-Passwort nach dem Reset' (Vorgabe 123456789)}.
// Holt den Zustand von /api/factory.
// 1.15.0: Neustart (rc_restart.h). rcWaitBack(cb,maxS) fragt ab 2,5 s jede
// Sekunde /rc_common.js ab und ruft cb(true), sobald das Modul wieder
// antwortet, oder cb(false) nach maxS Sekunden. rcRestart(msgEl,url) schickt
// POST /api/restart (bzw. url), zeigt die Wartezeit in msgEl (Element oder
// id) und laedt die Seite neu, sobald das Modul wieder da ist.
function rcWaitBack(cb,maxS){
  var t0=Date.now();maxS=maxS||45;
  function next(){if(Date.now()-t0>maxS*1000)cb(false);else setTimeout(poll,1000);}
  function poll(){var x=new XMLHttpRequest();x.open('GET','/rc_common.js?w='+Date.now(),true);x._rcOta=true;x.timeout=1500;
    x.onload=function(){if(x.status===200)cb(true);else next();};x.onerror=x.ontimeout=next;x.send();}
  setTimeout(poll,2500);
}
function rcRestart(msgEl,url){
  var m=typeof msgEl==='string'?document.getElementById(msgEl):msgEl,s=0;
  function say(t,c){if(m){m.textContent=t;m.style.color=c||'';}}
  var x=new XMLHttpRequest();x.open('POST',url||'/api/restart',true);x.send();
  say('Neustart …');
  var iv=setInterval(function(){s++;say('Neustart … '+s+' s');},1000);
  rcWaitBack(function(ok){clearInterval(iv);if(ok){say('Wieder da, Seite lädt neu …');location.reload();}
    else say('Keine Antwort. Mit dem WLAN des Moduls neu verbinden und die Seite neu laden.','#e8251a');},45);
}
function rcFactoryCard(el,o){
  o=o||{};var b1=o.btn||'btn btn-danger',b2=o.btn2||'btn';
  function h(s){return String(s).replace(/[&<>"]/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c];});}
  function post(u){return fetch(u,{method:'POST'}).then(function(r){return r.json();});}
  el.innerHTML='<button type="button" class="'+b1+'" data-f="open">Zur&uuml;cksetzen &hellip;</button>'+
   '<div data-f="dlg" style="display:none;border:2px solid #e8251a;border-radius:8px;padding:10px;margin-top:8px">'+
   '<b>Alles auf Werkseinstellung zur&uuml;cksetzen?</b><ul style="margin:6px 0;padding-left:18px">'+
   (o.items||[]).map(function(x){return '<li>'+h(x)+'</li>';}).join('')+'</ul>'+
   (o.keep?'<div style="font-size:12px;margin-bottom:6px">Bleibt erhalten: '+h(o.keep)+'</div>':'')+
   '<label data-f="sl" style="display:none;margin:6px 0"><input type="checkbox" data-f="snd"> Auch alle Sound-Dateien l&ouml;schen</label>'+
   '<div data-f="sw" style="display:none;color:#e8251a;font-size:12px">Gel&ouml;schte Sounds holt die R&uuml;ckhol-Kopie nicht zur&uuml;ck.</div>'+
   '<div style="font-size:12px;margin:6px 0">Vorher legt das Modul eine R&uuml;ckhol-Kopie der Einstellungen an.</div>'+
   '<button type="button" class="'+b1+'" data-f="yes">Ja, zur&uuml;cksetzen</button> <button type="button" class="'+b2+'" data-f="no">Abbrechen</button></div>'+
   '<div style="margin-top:8px"><button type="button" class="'+b2+'" data-f="undo" disabled>Letzten Reset r&uuml;ckg&auml;ngig</button></div>'+
   '<div data-f="st" style="margin-top:6px;font-size:12px"></div>';
  function q(n){return el.querySelector('[data-f="'+n+'"]');}
  var ap='';
  function state(){return fetch('/api/factory').then(function(r){return r.json();}).then(function(s){
    ap=s.ap||'';q('undo').disabled=!s.undo;q('sl').style.display=s.sounds?'flex':'none';}).catch(function(){});}
  function done(t){q('dlg').style.display='none';q('open').disabled=true;q('undo').disabled=true;
    q('st').textContent=t+' Das Modul startet neu.'+(ap?' WLAN danach wieder "'+ap+'", Passwort '+(o.pass||'123456789')+', Adresse 192.168.1.1.':'');}
  q('open').onclick=function(){q('dlg').style.display='block';};
  q('no').onclick=function(){q('dlg').style.display='none';};
  q('snd').onchange=function(){q('sw').style.display=q('snd').checked?'block':'none';};
  q('yes').onclick=function(){post('/api/factory/reset'+(q('snd').checked?'?sounds=1':'')).then(function(r){
    if(r.ok)done('Zurückgesetzt.');else q('st').textContent='Fehler: '+rcErrText(r.error);});};
  q('undo').onclick=function(){post('/api/factory/undo').then(function(r){
    if(r.ok){q('dlg').style.display='none';q('open').disabled=true;q('undo').disabled=true;q('st').textContent='Einstellungen zurückgeholt. Das Modul startet neu.';}
    else q('st').textContent='Fehler: '+rcErrText(r.error);});};
  state();
}
// 1.8.0: Leckagesensor (leak_sensor.h). el = leeres <div>, o = {row:'Klasse
// einer Zeile' (Vorgabe row), lbl:'Klasse der Beschriftung', btn:'Knopf-
// Klasse', post:function(obj){...} speichert obj (leak_mode/leak_sec/
// leak_tid/leak_thr bzw. leak_test:1)}.
// 1.13.0: o.pre = Schluessel-Vorsilbe ('leak_' Platz 0, 'leak2_' Platz 1),
// o.title = Anfang der Beschriftungen (Vorgabe 'Leck', z. B. 'Leck Port C').
// Zeilen: <div class=row><label>..</label><select|span|button></div>.
function rcLeakRows(el,o){
  o=o||{};o.pre=o.pre||'leak_';el._leak=o;var R=o.row||'row',B=o.btn||'btn',L=o.lbl?' class="'+o.lbl+'"':'',T=o.title||'Leck';
  function row(t,h){return '<div class="'+R+'"><label'+L+'>'+t+'</label>'+h+'</div>';}
  el.innerHTML=row(T+' Versorgung','<select data-l="mode"></select>')+
    row(T+' Alarm nach (s)','<select data-l="sec"></select>')+
    row(T+' Schwelle','<select data-l="thr"></select>')+
    row(T+' Telemetrie ID','<select data-l="tid"></select>')+
    row(T+' Status','<span data-l="st">-</span>')+
    row('Alarm testen','<button type="button" class="'+B+'" data-l="test">10 s</button>')+
    (o.short?'':'<div style="font-size:12px;opacity:.75;margin-top:4px">Wasserfühler (z. B. Grove Water Sensor) mit dem Signal an RX und GND an GND, +5V des Ports nie anschließen. '+
    'Ohne VCC: Fühler-VCC frei, der ESP misst mit seinem internen Pull-up. TX als VCC: Fühler-VCC an TX, deutlich empfindlicher. Modul S8050 (rotes Modul S/+/−): S an RX, + an TX, − an GND, nass ab 0,1 V, die Schwelle gilt dann nicht. '+
    'Schwelle: nass, wenn die Spannung darunter liegt (nur an Pins mit ADC, sonst und bei „Digital“ entscheidet der Logikpegel). '+
    'Telemetrie als Temperatur-Sensor: Wert 1 = Alarm (0/100), Wert 2 = gerade nass (0/100). Zwei Fühler oder mehrere Module brauchen verschiedene Telemetrie-IDs. Wirkt sofort, die Rolle nach einem Neustart.</div>');
  function q(n){return el.querySelector('[data-l="'+n+'"]');}
  rcFillSelect(q('mode'),RC_LEAK_MODES,0);rcFillSelect(q('thr'),RC_LEAK_THR,4);
  var s='';for(var i=1;i<=30;i++)s+='<option value="'+i+'">'+i+'</option>';q('sec').innerHTML=s;q('sec').value='3';
  s='';for(i=0;i<=31;i++)s+='<option value="'+i+'">'+i+'</option>';q('tid').innerHTML=s;q('tid').value=o.pre==='leak_'?'5':'6';
  ['mode','sec','thr','tid'].forEach(function(n){q(n).onchange=function(){rcLeakThrShow(el);if(o.post)o.post(rcLeakCollect(el));};});
  rcLeakThrShow(el);
  q('test').onclick=function(){var d={};d[o.pre+'test']=1;if(o.post)o.post(d);};
}
function rcLeakThrShow(el){var t=el.querySelector('[data-l="thr"]'),m=el.querySelector('[data-l="mode"]');if(t&&m)t.parentNode.style.display=m.value==='2'?'none':'';}
function rcLeakFill(el,d){
  var p=el&&el._leak?el._leak.pre:'leak_';
  if(!el||!d||d[p+'mode']===undefined)return;
  function q(n){return el.querySelector('[data-l="'+n+'"]');}
  q('mode').value=String(d[p+'mode']);q('sec').value=String(d[p+'sec']);q('tid').value=String(d[p+'tid']);
  if(d[p+'thr']!==undefined)q('thr').value=String(d[p+'thr']);
  rcLeakThrShow(el);
}
function rcLeakCollect(el){
  var p=el._leak?el._leak.pre:'leak_',r={};
  function v(n){return parseInt(el.querySelector('[data-l="'+n+'"]').value,10);}
  ['mode','sec','tid','thr'].forEach(function(n){r[p+n]=v(n);});
  return r;
}
// leak = Objekt "leak" bzw. "leak2" aus dem Status (fehlt = Fuehler laeuft nicht)
function rcLeakState(el,leak){
  if(!el)return;var s=el.querySelector('[data-l="st"]');if(!s)return;
  s.textContent=leak?(leak.state+(leak.mv>=0?' ('+leak.mv+' mV)':'')):'aus - Neustart nötig';
  s.style.color=leak&&leak.alarm?'#e8251a':'';
}
// Status jede Sekunde holen, solange el sichtbar ist. pick(d) liefert das
// Objekt "leak" aus der Antwort von url.
function rcLeakPoll(el,url,pick){
  if(!el||el._leakPoll)return;
  el._leakPoll=setInterval(function(){
    if(rcOtaBusy||el.offsetParent===null||document.hidden)return;
    fetch(url).then(function(r){return r.json();}).then(function(d){rcLeakState(el,pick(d));}).catch(function(){});
  },1000);
}
)JS";

static void sendCommonJs() {
    String head = "var RC_COMMON_VERSION='" RC_COMMON_VERSION "';var RC_ROLES='";
    head += uartRoleOptions();
    head += "';var RC_BAUDS='";
    head += uartBaudOptions();
    head += "';var RC_BAUD_AUTO=" + String(UART_BAUD_AUTO) + ";var RC_BAUD_VALUES=[";
    for (uint8_t i = 0; i < UART_BAUD_COUNT; i++) { if (i) head += ','; head += String(UART_BAUD_LIST[i]); }
    head += "];var RC_ROLE_BAUD=[";
    for (uint8_t r = 0; r < UROLE_COUNT; r++) { if (r) head += ','; head += String(uartRoleDefaultBaud(r)); }
    head += "];var RC_SPORT_IDS='";              // 1.6.0: S.Port Physical IDs
    head += sportPollOptions();
    head += "';var RC_SPORT_POLL=[";
    for (uint8_t i = 0; i < SPORT_ID_COUNT; i++) { if (i) head += ','; head += String(sportPollFromIndex(i)); }
    head += "];var RC_SPORT_SRC='";
    head += sportSourceOptions();
    head += "';var RC_LEAK_MODES='";            // 1.8.0: Leckagesensor
    head += LEAK_MODE_OPTIONS;
    head += "';var RC_LEAK_THR='";
    head += LEAK_THR_OPTIONS;
    const esp_partition_t* np = esp_ota_get_next_update_partition(nullptr);
    head += "';var RC_OTA_MAX=" + String(np ? (uint32_t)np->size : 0) + ";\n";   // 1.8.0: App-Bereich
    otaServer->sendHeader("Cache-Control", "max-age=300");
    otaServer->setContentLength(head.length() + strlen_P(RC_COMMON_JS));
    otaServer->send(200, "application/javascript", "");
    otaServer->sendContent(head);
    otaServer->sendContent_P(RC_COMMON_JS);
}

static void sendUartRoles() {
    String j = "{\"roles\":[";
    for (uint8_t r = 0; r < UROLE_COUNT; r++) {
        if (r) j += ',';
        j += "{\"id\":" + String(r) + ",\"name\":\"" + uartRoleName(r) + "\",\"baud\":" + String(uartRoleDefaultBaud(r)) + "}";
    }
    j += "],\"bauds\":[";
    for (uint8_t i = 0; i < UART_BAUD_COUNT; i++) { if (i) j += ','; j += String(UART_BAUD_LIST[i]); }
    j += "],\"auto\":" + String(UART_BAUD_AUTO) + "}";
    otaServer->sendHeader("Cache-Control", "no-cache");
    otaServer->send(200, "application/json", j);
}

void webCommonRegister(WebServer& server, void (*beforeRestart)()) {
    otaServer = &server;
    otaBeforeRestart = beforeRestart;
    server.on("/api/otaupdate", HTTP_POST, otaDone, otaData);
    server.on("/rc_common.js", HTTP_GET, sendCommonJs);
    server.on("/api/uartroles", HTTP_GET, sendUartRoles);
}

// ── JSON-Helfer ──────────────────────────────────────────────────────────
String webJsonEscape(const char* s) {
    String out;
    if (!s) return out;
    for (; *s; ++s) {
        switch (*s) {
            case '\\': out += "\\\\"; break;
            case '"':  out += "\\\""; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:   out += *s; break;
        }
    }
    return out;
}

static int valueStart(const String& body, const char* key) {
    String token = "\"" + String(key) + "\"";
    int p = body.indexOf(token);
    if (p < 0) return -1;
    p = body.indexOf(':', p + token.length());
    if (p < 0) return -1;
    p++;
    while (p < (int)body.length() && isspace((unsigned char)body[p])) p++;
    return p;
}

bool webJsonInt(const String& body, const char* key, int& out) {
    int p = valueStart(body, key);
    if (p < 0) return false;
    char* end = nullptr;
    long v = strtol(body.c_str() + p, &end, 10);
    if (end == body.c_str() + p) return false;
    out = (int)v;
    return true;
}

bool webJsonBool(const String& body, const char* key, bool& out) {
    int p = valueStart(body, key);
    if (p < 0) return false;
    if (body.startsWith("true", p))  { out = true;  return true; }
    if (body.startsWith("false", p)) { out = false; return true; }
    return false;
}

bool webJsonString(const String& body, const char* key, String& out) {
    int p = valueStart(body, key);
    if (p < 0 || p >= (int)body.length() || body[p] != '"') return false;
    p++;
    out = "";
    bool esc = false;
    while (p < (int)body.length()) {
        char c = body[p++];
        if (esc) {
            switch (c) {
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                default:  out += c;    break;   // " \ /
            }
            esc = false;
            continue;
        }
        if (c == '\\') { esc = true; continue; }
        if (c == '"') return true;
        out += c;
    }
    return false;
}
#endif
