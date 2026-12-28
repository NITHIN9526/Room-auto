#include <Arduino.h>

/*
  Smart Room Controller - ESP32
  - 4 relays (HW-316, active LOW), 4 TTP223 touch pads, 1 screen touch pad
  - OLED 128x64 I2C, DHT11 + auto fan mode, buzzer, hourly chime
  - Web dashboard + Android app on local Wi-Fi
*/

#include <WiFi.h>
#include <WebServer.h>
#include <time.h>
#include <U8g2lib.h>
#include <Wire.h>
#include <DHT.h>

// ---------- SETTINGS ----------
const char* WIFI_SSID = "your-wifi-ssid";
const char* WIFI_PASS = "your-wifi-password";

const long  GMT_OFFSET_SEC = 19800;   // IST = UTC+5:30
const char* NTP1 = "pool.ntp.org";
const char* NTP2 = "time.google.com";

String NAMES[4] = {"Room Light", "Fan", "Light1", "Plug"};
const int FAN_INDEX = 1;

float AUTO_ON_TEMP  = 30.0;           // fan ON above this (C)
float AUTO_HYST     = 1.5;            // fan OFF below ON - HYST

const unsigned long RETURN_TO_CLOCK_MS = 15000;

const int CHIME_FROM_HOUR = 0;
const int CHIME_TO_HOUR   = 23;

// ---------- PINS ----------
const int RELAY_PIN[4] = {25, 26, 27, 33};
const int TOUCH_PIN[4] = {5, 16, 17, 18};
const int SCREEN_BTN   = 19;
const int DHT_PIN      = 4;
const int BUZZER_PIN   = 23;          // active buzzer

// ---------- OBJECTS ----------
// 1.3" OLED (SH1106). For 0.96" SSD1306 use:
// U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

DHT dht(DHT_PIN, DHT11);
WebServer server(80);

// ---------- STATE ----------
bool relayOn[4] = {false, false, false, false};
bool autoFan = false;
float temp = NAN, hum = NAN;

int screen = 0;                       // 0 clock, 1 climate, 2 switches, 3 network
const int NUM_SCREENS = 4;
unsigned long lastScreenTouch = 0;

bool lastTouch[4] = {false, false, false, false};
bool lastScreenBtn = false;
unsigned long lastDebounce[5] = {0, 0, 0, 0, 0};
unsigned long lastDHT = 0;

// ---------- HELPERS ----------
void beep(int ms = 40) {
  digitalWrite(BUZZER_PIN, HIGH);
  delay(ms);
  digitalWrite(BUZZER_PIN, LOW);
}

void applyRelay(int i) {
  digitalWrite(RELAY_PIN[i], relayOn[i] ? LOW : HIGH);   // active LOW
}

void setRelay(int i, bool on) {
  relayOn[i] = on;
  applyRelay(i);
}

// ---------- WEB PAGE ----------
const char PAGE[] PROGMEM = R"HTML(
<!DOCTYPE html><html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#e9edf0">
<title>Room Control</title>
<style>
:root{--plate:#e9edf0;--panel:#fff;--ink:#1b2530;--mute:#667585;--line:#d5dce2;--lit:#f2a516;--litink:#2e1e00;--ok:#1f9d63;--bad:#d64545;color-scheme:light dark}
@media(prefers-color-scheme:dark){:root{--plate:#12171c;--panel:#1c242c;--ink:#e8edf2;--mute:#8d9aa8;--line:#2b3641;--litink:#2a1b00}}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;background:var(--plate);color:var(--ink);font:16px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;padding:max(16px,env(safe-area-inset-top)) 16px 32px}
main{max-width:460px;margin:0 auto}
header{display:flex;justify-content:space-between;align-items:center;margin:6px 2px 18px}
h1{font-size:24px;font-weight:650;margin:0;letter-spacing:-.015em}
.link{display:flex;align-items:center;gap:8px;font-size:13px;color:var(--mute)}
.dot{width:9px;height:9px;border-radius:50%;background:var(--bad)}
.live .dot{background:var(--ok)}
.climate{display:grid;grid-template-columns:1fr 1fr;background:var(--panel);border:1px solid var(--line);border-radius:22px;margin-bottom:14px}
.climate>div{padding:16px 18px}
.climate>div+div{border-left:1px solid var(--line)}
.num{font-size:40px;font-weight:600;letter-spacing:-.025em;font-variant-numeric:tabular-nums;line-height:1.05}
.num sup{font-size:16px;font-weight:500;color:var(--mute);margin-left:2px;position:relative;top:4px;vertical-align:top}
.lbl{font-size:13px;color:var(--mute);margin-top:4px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:12px;transition:opacity .2s}
body:not(.live) .grid{opacity:.45;pointer-events:none}
.tile{appearance:none;font:inherit;color:inherit;text-align:left;cursor:pointer;background:var(--panel);border:1px solid var(--line);border-radius:22px;padding:16px;min-height:140px;display:flex;flex-direction:column;gap:10px;transition:background .2s,border-color .2s,transform .1s}
.tile:active{transform:scale(.975)}
.tile.on{background:var(--lit);border-color:var(--lit);color:var(--litink)}
.ic{width:44px;height:44px;border-radius:14px;background:var(--plate);display:grid;place-items:center}
.tile.on .ic{background:rgba(255,255,255,.45)}
.ic svg{width:24px;height:24px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
.tile.on .blades{animation:spin 1.4s linear infinite;transform-origin:12px 12px}
@keyframes spin{to{transform:rotate(360deg)}}
.nm{font-size:17px;font-weight:600;margin-top:auto}
.row{display:flex;justify-content:space-between;align-items:center}
.st{font-size:14px;color:var(--mute)}
.tile.on .st{color:inherit;opacity:.75}
.pill{width:46px;height:26px;border-radius:13px;background:var(--line);position:relative;transition:background .2s}
.pill i{position:absolute;top:3px;left:3px;width:20px;height:20px;border-radius:50%;background:#fff;transition:transform .2s;box-shadow:0 1px 3px rgba(0,0,0,.25)}
.tile.on .pill{background:rgba(46,30,0,.8)}
.tile.on .pill i{transform:translateX(20px)}
.auto{display:flex;justify-content:space-between;align-items:center;gap:12px;background:var(--panel);border:1px solid var(--line);border-radius:22px;padding:16px 18px;margin-top:14px}
.seg{display:flex;background:var(--plate);border-radius:12px;padding:3px;flex:none}
.seg button{appearance:none;border:0;font:inherit;font-size:14px;font-weight:600;color:var(--mute);background:transparent;padding:8px 14px;border-radius:9px;cursor:pointer}
.seg button.act{background:var(--panel);color:var(--ink);box-shadow:0 1px 3px rgba(0,0,0,.18)}
button:focus-visible{outline:3px solid #2f6fed;outline-offset:2px}
details{background:var(--panel);border:1px solid var(--line);border-radius:22px;padding:16px 18px;margin-top:14px}
summary{font-weight:600;cursor:pointer}
fieldset{border:0;padding:0;margin:14px 0 0;display:grid;grid-template-columns:1fr 1fr;gap:8px}
legend{font-size:13px;color:var(--mute);margin-bottom:6px}
label{font-size:12px;color:var(--mute)}
input,#sv{width:100%;font:inherit;color:var(--ink);background:var(--plate);border:1px solid var(--line);border-radius:10px;padding:8px}
.wide{grid-column:1/-1}
#sv{margin-top:16px;background:var(--lit);color:#2a1b00;font-weight:600}
@media(prefers-reduced-motion:reduce){*{animation:none!important;transition:none!important}}
</style></head><body>
<main>
<header><h1>Room</h1><div class="link" id="lk"><span class="dot"></span><span id="ls">Connecting</span></div></header>
<section class="climate">
 <div><div class="num" id="t">--</div><div class="lbl">Temperature</div></div>
 <div><div class="num" id="h">--</div><div class="lbl">Humidity</div></div>
</section>
<section class="grid" id="g"></section>
<section class="auto">
 <div><div class="nm" style="margin:0">Fan mode</div><div class="lbl" id="am">&nbsp;</div></div>
 <div class="seg"><button id="bm" onclick="sa(false)">Manual</button><button id="ba" onclick="sa(true)">Auto</button></div>
</section>
<details id="set"><summary>Settings: names, timers, fan</summary>
<form id="f"><div id="fs"></div><button id="sv">Save</button><div class="lbl" id="msg"></div></form></details>
</main>
<script>
const IC=[
'<svg viewBox="0 0 24 24"><path d="M9 18h6M10 21h4M12 3a6 6 0 0 0-3.5 10.9c.6.5 1 1.2 1 2v.1h5v-.1c0-.8.4-1.5 1-2A6 6 0 0 0 12 3z"/></svg>',
'<svg viewBox="0 0 24 24"><g class="blades"><ellipse cx="12" cy="6.6" rx="2.5" ry="4"/><ellipse cx="12" cy="6.6" rx="2.5" ry="4" transform="rotate(120 12 12)"/><ellipse cx="12" cy="6.6" rx="2.5" ry="4" transform="rotate(240 12 12)"/></g><circle cx="12" cy="12" r="1.2"/></svg>',
'<svg viewBox="0 0 24 24"><path d="M9 3v5M15 3v5M7 8h10v3a5 5 0 0 1-10 0V8zM12 16v5"/></svg>'];
let S=null;
const q=id=>document.getElementById(id);
function live(ok){document.body.classList.toggle('live',ok);q('ls').textContent=ok?'Connected':'Offline'}
function render(){
 if(!S)return;
 q('t').innerHTML=S.t==null?'--':S.t.toFixed(1)+'<sup>&deg;C</sup>';
 q('h').innerHTML=S.h==null?'--':Math.round(S.h)+'<sup>%</sup>';
 q('g').innerHTML=S.r.map((r,i)=>{
  const st=(i===1&&S.auto)?(r.on?'On (auto)':'Off (auto)'):(r.on?'On':'Off');
  return '<button class="tile'+(r.on?' on':'')+'" aria-pressed="'+r.on+'" onclick="tg('+i+')">'+
  '<span class="ic">'+[IC[0],IC[1],IC[0],IC[2]][i]+'</span><span class="nm">'+r.n+'</span>'+
  '<span class="row"><span class="st">'+st+'</span><span class="pill"><i></i></span></span></button>';
 }).join('');
 q('bm').className=S.auto?'':'act';
 q('ba').className=S.auto?'act':'';
 q('am').textContent=S.auto?'Fan runs on its own above '+S.thr+'\u00B0C':'Fan follows its switch';
}
function load(){
 fetch('/state').then(r=>r.json()).then(s=>{S=s;live(true);render()}).catch(()=>live(false));
}
function tg(i){
 if(!S)return;S.r[i].on=!S.r[i].on;if(i===1)S.auto=false;render();
 fetch('/toggle?i='+i).then(load).catch(()=>live(false));
}
function sa(w){
 if(!S||S.auto===w)return;S.auto=w;render();
 fetch('/auto').then(load).catch(()=>live(false));
}
function field(label,name,type,value,cls){
 return '<label class="'+(cls||'')+'">'+label+'<input name="'+name+'" type="'+type+'" value="'+value+'"'+
 (type==='number'?' step="0.1" required':'')+(type==='text'?' maxlength="13"':'')+'></label>';
}
q('set').ontoggle=()=>{
 if(!q('set').open)return;
 q('msg').textContent='';
 fetch('/status').then(r=>r.json()).then(d=>{
  q('fs').innerHTML=[0,1,2,3].map(i=>'<fieldset><legend>Switch '+(i+1)+'</legend>'+
   field('Name','name'+i,'text',d['n'+i],'wide')+field('On time','on'+i,'time',d['on'+i])+
   field('Off time','off'+i,'time',d['off'+i])+'</fieldset>').join('')+
   '<fieldset><legend>Fan auto temperature (\u00B0C)</legend>'+field('On at','fanOn','number',d.fanOn)+
   field('Off at','fanOff','number',d.fanOff)+'</fieldset>';
 }).catch(()=>live(false));
};
q('f').onsubmit=e=>{
 e.preventDefault();
 const p=new URLSearchParams(new FormData(q('f')));
 if(+p.get('fanOn')<=+p.get('fanOff')){q('msg').textContent='Fan on temperature must be higher than off';return}
 fetch('/set?'+p,{method:'POST'}).then(()=>{q('msg').textContent='Saved';load()}).catch(()=>q('msg').textContent='Not saved. Check Wi-Fi.');
};
load();
setInterval(()=>{if(!document.hidden)load()},2000);
</script></body></html>
)HTML";

void handleRoot() { server.send_P(200, "text/html", PAGE); }

void handleState() {
  String j = "{\"t\":";
  j += isnan(temp) ? "null" : String(temp, 1);
  j += ",\"h\":";
  j += isnan(hum) ? "null" : String(hum, 0);
  j += ",\"auto\":";
  j += autoFan ? "true" : "false";
  j += ",\"thr\":" + String(AUTO_ON_TEMP, 1) + ",\"r\":[";
  for (int i = 0; i < 4; i++) {
    if (i) j += ",";
    j += "{\"n\":\"" + String(NAMES[i]) + "\",\"on\":" + (relayOn[i] ? "true" : "false") + "}";
  }
  j += "]}";
  server.send(200, "application/json", j);
}

void handleAuto() {
  autoFan = !autoFan;
  beep();
  server.send(200, "text/plain", "ok");
}

// ---------- DISPLAY ----------
void drawHeader(const char* title) {
  u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.drawStr(0, 10, title);
  u8g2.drawHLine(0, 13, 128);
}

void drawScreen() {
  u8g2.clearBuffer();
  struct tm t;
  bool haveTime = getLocalTime(&t, 10);
  char buf[32];

  if (screen == 0) {                       // CLOCK
    if (haveTime) {
      strftime(buf, sizeof(buf), "%I:%M", &t);
      u8g2.setFont(u8g2_font_logisoso26_tn);
      u8g2.drawStr(4, 40, buf);
      strftime(buf, sizeof(buf), "%S", &t);
      u8g2.setFont(u8g2_font_logisoso16_tn);
      u8g2.drawStr(84, 40, buf);
      strftime(buf, sizeof(buf), "%p", &t);
      u8g2.setFont(u8g2_font_7x13B_tf);
      u8g2.drawStr(100, 14, buf);
      strftime(buf, sizeof(buf), "%a, %d %b %Y", &t);
      u8g2.setFont(u8g2_font_7x13_tf);
      u8g2.drawStr(4, 60, buf);
    } else {
      u8g2.setFont(u8g2_font_7x13_tf);
      u8g2.drawStr(10, 36, "Syncing time...");
    }
  }
  else if (screen == 1) {                  // CLIMATE
    drawHeader("Climate");
    u8g2.setFont(u8g2_font_logisoso20_tn);
    if (isnan(temp)) snprintf(buf, sizeof(buf), "--");
    else snprintf(buf, sizeof(buf), "%.1f", temp);
    u8g2.drawStr(4, 42, buf);
    u8g2.setFont(u8g2_font_7x13_tf);
    u8g2.drawStr(70, 42, "C");
    if (isnan(hum)) snprintf(buf, sizeof(buf), "Humidity: --");
    else snprintf(buf, sizeof(buf), "Humidity: %.0f%%", hum);
    u8g2.drawStr(4, 60, buf);
  }
  else if (screen == 2) {                  // SWITCHES
    u8g2.setFont(u8g2_font_7x13_tf);
    for (int i = 0; i < 4; i++) {
      int y = 13 + i * 15;
      if (i == FAN_INDEX && autoFan) snprintf(buf, sizeof(buf), "%s (auto)", NAMES[i].c_str());
      else snprintf(buf, sizeof(buf), "%s", NAMES[i].c_str());
      u8g2.drawStr(2, y, buf);

      const char* st = relayOn[i] ? "ON" : "OFF";
      int w = u8g2.getStrWidth(st);
      int x = 126 - w;
      if (relayOn[i]) {
        u8g2.drawRBox(x - 3, y - 11, w + 6, 14, 2);
        u8g2.setDrawColor(0);
        u8g2.drawStr(x, y, st);
        u8g2.setDrawColor(1);
      } else {
        u8g2.drawStr(x, y, st);
      }
    }
  }
  else {                                   // NETWORK
    drawHeader("Network");
    u8g2.setFont(u8g2_font_6x12_tf);
    if (WiFi.status() == WL_CONNECTED) {
      u8g2.drawStr(0, 28, "Open in browser:");
      u8g2.drawStr(0, 42, WiFi.localIP().toString().c_str());
      snprintf(buf, sizeof(buf), "Signal: %d dBm", WiFi.RSSI());
      u8g2.drawStr(0, 58, buf);
    } else {
      u8g2.drawStr(0, 36, "Wi-Fi disconnected");
    }
  }
  u8g2.sendBuffer();
}

// ---------- INPUTS ----------
void readTouches() {
  unsigned long now = millis();

  for (int i = 0; i < 4; i++) {
    bool t = digitalRead(TOUCH_PIN[i]);
    if (t && !lastTouch[i] && now - lastDebounce[i] > 300) {
      lastDebounce[i] = now;
      if (i == FAN_INDEX) autoFan = false;
      setRelay(i, !relayOn[i]);
      beep();
    }
    lastTouch[i] = t;
  }

  bool s = digitalRead(SCREEN_BTN);
  if (s && !lastScreenBtn && now - lastDebounce[4] > 300) {
    lastDebounce[4] = now;
    screen = (screen + 1) % NUM_SCREENS;
    lastScreenTouch = now;
    beep(20);
  }
  lastScreenBtn = s;
}

void readClimate() {
  if (millis() - lastDHT < 2500) return;
  lastDHT = millis();
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t)) temp = t;
  if (!isnan(h)) hum = h;

  if (autoFan && !isnan(temp)) {
    if (temp >= AUTO_ON_TEMP && !relayOn[FAN_INDEX]) setRelay(FAN_INDEX, true);
    else if (temp <= AUTO_ON_TEMP - AUTO_HYST && relayOn[FAN_INDEX]) setRelay(FAN_INDEX, false);
  }
}

// ---------- ANDROID APP SUPPORT ----------
#include <Preferences.h>

Preferences store;
String onAt[4], offAt[4];   // "HH:MM", empty = no timer
bool savedAuto = false;

void sendStatus() {
  char clk[9] = "--:--";
  struct tm t;
  if (getLocalTime(&t, 10)) strftime(clk, sizeof(clk), "%H:%M:%S", &t);

  String j = "{\"time\":\"" + String(clk) + "\",\"temp\":";
  j += isnan(temp) ? String("null") : String(temp, 1);
  j += ",\"hum\":";
  j += isnan(hum) ? String("null") : String(hum, 0);
  j += ",\"sw\":[";
  for (int i = 0; i < 4; i++) j += String(relayOn[i] ? "true" : "false") + (i < 3 ? "," : "]");
  for (int i = 0; i < 4; i++)
    j += ",\"on" + String(i) + "\":\"" + onAt[i] + "\",\"off" + String(i) + "\":\"" + offAt[i] + "\"";
  for (int i = 0; i < 4; i++) j += ",\"n" + String(i) + "\":\"" + NAMES[i] + "\"";
  j += ",\"auto\":" + String(autoFan ? "true" : "false");
  j += ",\"fanOn\":" + String(AUTO_ON_TEMP, 1);
  j += ",\"fanOff\":" + String(AUTO_ON_TEMP - AUTO_HYST, 1) + "}";
  server.send(200, "application/json", j);
}

// Serves both the app (?ch=) and your web page (?i=)
void appToggle() {
  String arg = server.hasArg("ch") ? server.arg("ch") : server.arg("i");
  int i = arg.length() ? arg.toInt() : -1;
  if (i >= 0 && i < 4) {
    if (i == FAN_INDEX) autoFan = false;
    setRelay(i, !relayOn[i]);
    beep();
  }
  sendStatus();
}

// Removes characters that would break the page or JSON
String cleanName(String n) {
  for (const char* c = "\"\\<>&"; *c; c++) n.replace(String(*c), "");
  n.trim();
  return n.substring(0, 13);   // fits the OLED
}

void appSet() {
  for (int i = 0; i < 4; i++) {
    String k = "name" + String(i);
    if (server.hasArg(k)) {
      String n = cleanName(server.arg(k));
      if (n.length()) { NAMES[i] = n; store.putString(k.c_str(), n); }
    }
    String a = "on" + String(i), b = "off" + String(i);
    if (server.hasArg(a)) { onAt[i] = server.arg(a); store.putString(a.c_str(), onAt[i]); }
    if (server.hasArg(b)) { offAt[i] = server.arg(b); store.putString(b.c_str(), offAt[i]); }
  }
  if (server.hasArg("auto")) autoFan = server.arg("auto") == "1";
  if (server.hasArg("fanOn") && server.hasArg("fanOff")) {
    float hi = server.arg("fanOn").toFloat(), lo = server.arg("fanOff").toFloat();
    if (hi > lo) {
      AUTO_ON_TEMP = hi;
      AUTO_HYST = hi - lo;
      store.putFloat("fanOn", hi);
      store.putFloat("hyst", AUTO_HYST);
    }
  }
  sendStatus();
}

void appBegin() {
  store.begin("room");
  for (int i = 0; i < 4; i++) {
    onAt[i] = store.getString(("on" + String(i)).c_str(), "");
    offAt[i] = store.getString(("off" + String(i)).c_str(), "");
    NAMES[i] = store.getString(("name" + String(i)).c_str(), NAMES[i]);
  }
  AUTO_ON_TEMP = store.getFloat("fanOn", AUTO_ON_TEMP);
  AUTO_HYST = store.getFloat("hyst", AUTO_HYST);
  autoFan = savedAuto = store.getBool("auto", false);

  server.on("/status", sendStatus);
  server.on("/set", appSet);
  server.on("/toggle", appToggle);
}

void appLoop() {
  if (autoFan != savedAuto) {
    savedAuto = autoFan;
    store.putBool("auto", autoFan);
  }

  static int lastMinute = -1;
  struct tm t;
  if (!getLocalTime(&t, 0) || t.tm_min == lastMinute) return;
  lastMinute = t.tm_min;

  char hm[6];
  strftime(hm, sizeof(hm), "%H:%M", &t);
  for (int i = 0; i < 4; i++) {
    if (onAt[i] == hm) setRelay(i, true);
    if (offAt[i] == hm) setRelay(i, false);
  }
}

// ---------- SETUP / LOOP ----------
void setup() {
  Serial.begin(115200);

  // Relays: write HIGH first so they don't click at boot (active LOW)
  for (int i = 0; i < 4; i++) {
    digitalWrite(RELAY_PIN[i], HIGH);
    pinMode(RELAY_PIN[i], OUTPUT);
  }
  for (int i = 0; i < 4; i++) pinMode(TOUCH_PIN[i], INPUT_PULLDOWN);
  pinMode(SCREEN_BTN, INPUT_PULLDOWN);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  dht.begin();
  u8g2.begin();

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_7x13_tf);
  u8g2.drawStr(6, 36, "Connecting Wi-Fi...");
  u8g2.sendBuffer();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(250);

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.print("Wi-Fi connected. Open: http://");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println();
    Serial.println("Wi-Fi FAILED - check name/password and 2.4 GHz");
  }

  configTime(GMT_OFFSET_SEC, 0, NTP1, NTP2);

  appBegin();   // app routes, also handles /toggle for the web page
  server.on("/", handleRoot);
  server.on("/state", handleState);
  server.on("/auto", handleAuto);
  server.begin();

  beep(100);
}

void loop() {
  server.handleClient();
  appLoop();
  readTouches();
  readClimate();

  // Wi-Fi auto-reconnect
  static unsigned long lastWifiCheck = 0;
  if (millis() - lastWifiCheck > 10000) {
    lastWifiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) WiFi.reconnect();
  }

  // Hourly chime: 2 beeps when the hour changes
  static int lastChimeHour = -1;
  struct tm tc;
  if (getLocalTime(&tc, 0)) {
    if (tc.tm_min == 0 && tc.tm_hour != lastChimeHour) {
      lastChimeHour = tc.tm_hour;
      if (tc.tm_hour >= CHIME_FROM_HOUR && tc.tm_hour <= CHIME_TO_HOUR) {
        beep(80); delay(150); beep(80);
      }
    }
  }

  // Return to clock after idle
  if (screen != 0 && millis() - lastScreenTouch > RETURN_TO_CLOCK_MS) screen = 0;

  // Refresh display ~5 times/sec
  static unsigned long lastDraw = 0;
  if (millis() - lastDraw > 200) {
    lastDraw = millis();
    drawScreen();
  }
}
