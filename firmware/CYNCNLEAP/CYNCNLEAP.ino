#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>

/*
  CYNCNLEAP Smart Information Hub
  Single-file firmware for NodeMCU ESP8266
  Offline premium dashboard + hotspot + captive portal
  Compatible with ESP8266 Arduino Core 3.1.2
*/

static const char* DEVICE_NAME = "CYNCNLEAP Smart Information Hub";
static const char* FIRMWARE_VERSION = "3.0.1";
// Copy config.example.h to config.h and set your own unique passphrase.
#include "config.h"
static constexpr char AP_SSID[] = CYNCNLEAP_AP_SSID;
static constexpr char AP_PASSWORD[] = CYNCNLEAP_AP_PASSWORD;
static_assert(sizeof(AP_SSID) > 1 && sizeof(AP_SSID) <= 33, "SSID must contain 1-32 bytes");
static_assert(sizeof(AP_PASSWORD) >= 13 && sizeof(AP_PASSWORD) <= 64, "Set a unique 12-63 byte AP passphrase in config.h");

static const uint8_t AP_CHANNEL = 6;
static const uint8_t AP_MAX_CLIENTS = 8;
static const float AP_OUTPUT_POWER_DBM = 20.5f;

static const IPAddress AP_IP(192, 168, 4, 1);
static const IPAddress AP_GATEWAY(192, 168, 4, 1);
static const IPAddress AP_SUBNET(255, 255, 255, 0);

static const byte DNS_PORT = 53;

DNSServer dnsServer;
ESP8266WebServer server(80);
static bool portalReady = false;

struct CountryInfo {
  const char* code;
  const char* name;
  const char* flag;
  const char* market;
  const char* timezoneLabel;
  int16_t utcOffsetMinutes;
  uint16_t openMinute;
  uint16_t closeMinute;
  const char* usdRate;
  const char* gold24;
  const char* gold22;
  const char* note;
};

static const CountryInfo COUNTRIES[] = {
  {"IN", "India", "🇮🇳", "BSE Sensex", "UTC+05:30", 330, 555, 930, "1 USD = ₹92.4986", "₹11246.28/g", "₹10309.09/g", "Asia-Pacific market view"},
  {"US", "USA", "🇺🇸", "NYSE Composite", "UTC-05:00", -300, 570, 960, "1 USD = $1.0000", "$121.58/g", "$111.45/g", "Wall Street market view"},
  {"UK", "UK", "🇬🇧", "FTSE 100", "UTC+00:00", 0, 480, 990, "1 USD = £0.7665", "£93.19/g", "£85.43/g", "London trading window"},
  {"DE", "Germany", "🇩🇪", "DAX", "UTC+01:00", 60, 540, 1050, "1 USD = €0.9191", "€111.75/g", "€102.43/g", "European market view"},
  {"JP", "Japan", "🇯🇵", "Nikkei 225", "UTC+09:00", 540, 540, 930, "1 USD = ¥161.1900", "¥19597.99/g", "¥17964.83/g", "Tokyo trading window"},
  {"AE", "UAE", "🇦🇪", "DFM General Index", "UTC+04:00", 240, 600, 885, "1 USD = AED 3.6725", "AED 446.51/g", "AED 409.30/g", "Middle-East market view"},
  {"SG", "Singapore", "🇸🇬", "STI", "UTC+08:00", 480, 540, 1020, "1 USD = S$1.2926", "S$157.16/g", "S$144.06/g", "Southeast Asia trading"},
  {"AU", "Australia", "🇦🇺", "ASX 200", "UTC+11:00", 660, 600, 960, "1 USD = A$1.5172", "A$184.47/g", "A$169.09/g", "Pacific market view"},
  {"CA", "Canada", "🇨🇦", "S&P/TSX Composite", "UTC-05:00", -300, 570, 960, "1 USD = C$1.4238", "C$173.11/g", "C$158.68/g", "North America market"},
  {"FR", "France", "🇫🇷", "CAC 40", "UTC+01:00", 60, 540, 1050, "1 USD = €0.9191", "€111.75/g", "€102.43/g", "European market view"}
};

static const size_t COUNTRY_COUNT = sizeof(COUNTRIES) / sizeof(COUNTRIES[0]);

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

String jsonEscape(const String& input) {
  String out;
  out.reserve(input.length() + 12);
  for (size_t i = 0; i < input.length(); ++i) {
    const char c = input.charAt(i);
    switch (c) {
      case '\\': out += F("\\\\"); break;
      case '"':  out += F("\\\""); break;
      case '\b': out += F("\\b"); break;
      case '\f': out += F("\\f"); break;
      case '\n': out += F("\\n"); break;
      case '\r': out += F("\\r"); break;
      case '\t': out += F("\\t"); break;
      default:
        if (static_cast<uint8_t>(c) < 0x20) {
          out += '?';
        } else {
          out += c;
        }
        break;
    }
  }
  return out;
}

String twoDigits(uint16_t value) {
  return (value < 10) ? (String('0') + String(value)) : String(value);
}

String formatUptime(uint32_t ms) {
  uint32_t total = ms / 1000UL;
  uint32_t days = total / 86400UL;
  total %= 86400UL;
  uint32_t hours = total / 3600UL;
  total %= 3600UL;
  uint32_t mins = total / 60UL;
  uint32_t secs = total % 60UL;

  String text;
  text.reserve(32);
  if (days > 0) {
    text += String(days); text += F("d ");
  }
  text += twoDigits(hours); text += F("h ");
  text += twoDigits(mins); text += F("m ");
  text += twoDigits(secs); text += F("s");
  return text;
}

String formatBytes(uint32_t bytes) {
  if (bytes >= 1024UL * 1024UL) {
    return String(static_cast<float>(bytes) / 1048576.0f, 2) + F(" MB");
  }
  if (bytes >= 1024UL) {
    return String(static_cast<float>(bytes) / 1024.0f, 2) + F(" KB");
  }
  return String(bytes) + F(" B");
}

const CountryInfo* findCountryByCode(const String& code) {
  for (size_t i = 0; i < COUNTRY_COUNT; ++i) {
    if (code.equalsIgnoreCase(COUNTRIES[i].code)) {
      return &COUNTRIES[i];
    }
  }
  return &COUNTRIES[0];
}

void sendNoCacheHeaders() {
  server.sendHeader(F("Cache-Control"), F("no-store, no-cache, must-revalidate, max-age=0"));
  server.sendHeader(F("Pragma"), F("no-cache"));
  server.sendHeader(F("Expires"), F("-1"));
  server.sendHeader(F("X-Content-Type-Options"), F("nosniff"));
  server.sendHeader(F("X-Frame-Options"), F("DENY"));
}

void sendJsonResponse(const String& payload, int statusCode = 200) {
  sendNoCacheHeaders();
  server.send(statusCode, F("application/json; charset=utf-8"), payload);
}

void captiveRedirect() {
  sendNoCacheHeaders();
  server.sendHeader(F("Location"), String(F("http://")) + AP_IP.toString() + F("/"), true);
  server.send(302, F("text/plain"), F("Redirecting to CYNCNLEAP"));
}

void appendJsonKey(String& json, const char* key) {
  json += '"';
  json += key;
  json += "\":";
}

void appendJsonPair(String& json, const char* key, const String& value, bool quote = true, bool comma = true) {
  appendJsonKey(json, key);
  if (quote) {
    json += '"';
    json += jsonEscape(value);
    json += '"';
  } else {
    json += value;
  }
  if (comma) json += ',';
}

void appendJsonPair(String& json, const char* key, const char* value, bool quote = true, bool comma = true) {
  appendJsonPair(json, key, String(value ? value : ""), quote, comma);
}

void appendJsonPair(String& json, const char* key, long value, bool comma = true) {
  appendJsonKey(json, key);
  json += String(value);
  if (comma) json += ',';
}

void appendJsonPair(String& json, const char* key, unsigned long value, bool comma = true) {
  appendJsonKey(json, key);
  json += String(value);
  if (comma) json += ',';
}

void appendJsonPair(String& json, const char* key, bool value, bool comma = true) {
  appendJsonKey(json, key);
  json += value ? F("true") : F("false");
  if (comma) json += ',';
}

uint32_t jsonFlashSizeMB() {
  return static_cast<uint32_t>(ESP.getFlashChipRealSize() / (1024UL * 1024UL));
}


// -----------------------------------------------------------------------------
// Data builders
// -----------------------------------------------------------------------------

String buildStatusJson() {
  const uint32_t freeHeap = ESP.getFreeHeap();
  const uint32_t flashBytes = ESP.getFlashChipRealSize();
  const uint32_t sketchBytes = ESP.getSketchSize();
  const uint32_t freeSketchBytes = ESP.getFreeSketchSpace();
  const uint32_t uptimeMs = millis();

  String json;
  json.reserve(512);
  json += '{';
  appendJsonPair(json, "status", "ok");
  appendJsonPair(json, "deviceName", DEVICE_NAME);
  appendJsonPair(json, "firmwareVersion", FIRMWARE_VERSION);
  appendJsonPair(json, "ssid", AP_SSID);
  appendJsonPair(json, "ip", WiFi.softAPIP().toString());
  appendJsonPair(json, "clients", static_cast<long>(WiFi.softAPgetStationNum()));
  appendJsonPair(json, "channel", static_cast<long>(AP_CHANNEL));
  appendJsonPair(json, "free_heap", static_cast<unsigned long>(freeHeap));
  appendJsonPair(json, "cpu_mhz", static_cast<long>(ESP.getCpuFreqMHz()));
  appendJsonPair(json, "flash_mb", static_cast<unsigned long>(flashBytes / (1024UL * 1024UL)));
  appendJsonPair(json, "uptime", formatUptime(uptimeMs));
  appendJsonPair(json, "chip", "ESP8266");
  appendJsonPair(json, "reset_reason", ESP.getResetReason());
  appendJsonPair(json, "sketch_kb", static_cast<unsigned long>(sketchBytes / 1024UL));
  appendJsonPair(json, "free_sketch_kb", static_cast<unsigned long>(freeSketchBytes / 1024UL), false);
  json += '}';
  return json;
}

String buildWifiJson() {
  String json;
  json.reserve(256);
  json += '{';
  appendJsonPair(json, "ssid", AP_SSID);
  appendJsonPair(json, "security", "WPA2-PSK");
  appendJsonPair(json, "ip", WiFi.softAPIP().toString());
  appendJsonPair(json, "gateway", AP_GATEWAY.toString());
  appendJsonPair(json, "subnet", AP_SUBNET.toString());
  appendJsonPair(json, "channel", static_cast<long>(AP_CHANNEL));
  appendJsonPair(json, "clients", static_cast<long>(WiFi.softAPgetStationNum()));
  appendJsonPair(json, "power_dbm", String(AP_OUTPUT_POWER_DBM, 1), false);
  json += '}';
  return json;
}

String buildDashboardJson(const String& selectedCode) {
  const CountryInfo* selected = findCountryByCode(selectedCode);

  String json;
  json.reserve(4096);
  json += '{';

  appendJsonPair(json, "status", "ok");
  appendJsonPair(json, "selectedCountryCode", selected->code);
  appendJsonPair(json, "selectedCountryName", selected->name);
  appendJsonPair(json, "selectedMarket", selected->market);
  appendJsonPair(json, "selectedFlag", selected->flag);
  appendJsonPair(json, "selectedTimezone", selected->timezoneLabel);
  appendJsonPair(json, "selectedUtcOffsetMinutes", static_cast<long>(selected->utcOffsetMinutes));
  appendJsonPair(json, "selectedOpenMinute", static_cast<long>(selected->openMinute));
  appendJsonPair(json, "selectedCloseMinute", static_cast<long>(selected->closeMinute));
  appendJsonPair(json, "selectedUsdRate", selected->usdRate);
  appendJsonPair(json, "selectedGold24", selected->gold24);
  appendJsonPair(json, "selectedGold22", selected->gold22);
  appendJsonPair(json, "selectedNote", selected->note);

  json += F("\"countries\":[");
  for (size_t i = 0; i < COUNTRY_COUNT; ++i) {
    const CountryInfo& c = COUNTRIES[i];
    json += '{';
    appendJsonPair(json, "code", c.code);
    appendJsonPair(json, "name", c.name);
    appendJsonPair(json, "flag", c.flag);
    appendJsonPair(json, "market", c.market);
    appendJsonPair(json, "timezoneLabel", c.timezoneLabel);
    appendJsonPair(json, "utcOffsetMinutes", static_cast<long>(c.utcOffsetMinutes));
    appendJsonPair(json, "openMinute", static_cast<long>(c.openMinute));
    appendJsonPair(json, "closeMinute", static_cast<long>(c.closeMinute));
    appendJsonPair(json, "usdRate", c.usdRate);
    appendJsonPair(json, "gold24", c.gold24);
    appendJsonPair(json, "gold22", c.gold22);
    appendJsonPair(json, "note", c.note, true, false);
    json += '}';
    if (i + 1 < COUNTRY_COUNT) json += ',';
  }
  json += "]}";
  return json;
}

// -----------------------------------------------------------------------------
// HTML / CSS / JS
// -----------------------------------------------------------------------------

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en" data-theme="dark">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>CYNCNLEAP | Smart Information Hub</title>
  <meta name="theme-color" content="#081223">
  <style>
    :root{
      --bg:#060b14;
      --bg2:#0b1526;
      --panel:rgba(15,24,41,.72);
      --panel2:rgba(22,34,55,.72);
      --line:rgba(255,255,255,.08);
      --line2:rgba(255,255,255,.14);
      --text:#eef4ff;
      --muted:#91a4c2;
      --blue:#4ea1ff;
      --green:#23e6a0;
      --red:#ff5c71;
      --gold:#f3d36f;
      --purple:#a78bfa;
      --cyan:#22d3ee;
      --ocean:#38bdf8;
      --slate:#94a3b8;
      --shadow:0 24px 80px rgba(0,0,0,.38);
      --radius:24px;
      --accent:var(--blue);
      --accentGlow:rgba(78,161,255,.28);
    }

    html[data-theme="blue"]{ --accent:var(--blue); --accentGlow:rgba(78,161,255,.28); }
    html[data-theme="green"]{ --accent:var(--green); --accentGlow:rgba(35,230,160,.25); }
    html[data-theme="purple"]{ --accent:var(--purple); --accentGlow:rgba(167,139,250,.24); }
    html[data-theme="gold"]{ --accent:var(--gold); --accentGlow:rgba(243,211,111,.24); }
    html[data-theme="cyber"]{ --accent:var(--cyan); --accentGlow:rgba(34,211,238,.26); }
    html[data-theme="ocean"]{ --accent:var(--ocean); --accentGlow:rgba(56,189,248,.26); }
    html[data-theme="dark"]{ --accent:var(--blue); --accentGlow:rgba(78,161,255,.28); }
    html[data-theme="corporate"]{ --accent:var(--slate); --accentGlow:rgba(148,163,184,.24); }

    *{ box-sizing:border-box; }
    html,body{
      margin:0;
      min-height:100%;
      background:
        radial-gradient(circle at top left, rgba(78,161,255,.16), transparent 26%),
        radial-gradient(circle at bottom right, rgba(35,230,160,.12), transparent 24%),
        linear-gradient(180deg, #04070c 0%, var(--bg) 100%);
      color:var(--text);
      font-family:Arial,Helvetica,sans-serif;
      overflow-x:hidden;
      scroll-behavior:smooth;
    }

    body::before, body::after{
      content:"";
      position:fixed;
      width:340px;
      height:340px;
      border-radius:50%;
      filter:blur(90px);
      pointer-events:none;
      z-index:0;
      opacity:.28;
    }
    body::before{ top:-120px; left:-100px; background:var(--accentGlow); animation:floatOrbA 18s ease-in-out infinite; }
    body::after{ right:-120px; bottom:-120px; background:rgba(167,139,250,.18); animation:floatOrbB 22s ease-in-out infinite; }

    .bg-grid{
      position:fixed;
      inset:0;
      pointer-events:none;
      background-image:
        linear-gradient(rgba(255,255,255,.03) 1px, transparent 1px),
        linear-gradient(90deg, rgba(255,255,255,.03) 1px, transparent 1px);
      background-size:60px 60px;
      opacity:.28;
      mask-image:linear-gradient(180deg, rgba(0,0,0,.7), transparent 95%);
      z-index:0;
    }

    .particles{
      position:fixed;
      inset:0;
      pointer-events:none;
      overflow:hidden;
      z-index:0;
    }
    .particle{
      position:absolute;
      bottom:-40px;
      border-radius:50%;
      background:rgba(255,255,255,.12);
      animation:rise linear infinite;
    }

    .wrap{
      position:relative;
      z-index:1;
      min-height:100vh;
      padding:22px;
    }

    .shell{
      max-width:1600px;
      margin:0 auto;
      display:grid;
      grid-template-columns:290px minmax(0,1fr);
      gap:18px;
    }

    .panel,
    .sidebar,
    .topbar,
    .footer,
    .loadingPanel,
    .toast{
      border:1px solid var(--line);
      background:linear-gradient(180deg, rgba(255,255,255,.07), rgba(255,255,255,.03));
      backdrop-filter:blur(16px);
      -webkit-backdrop-filter:blur(16px);
      box-shadow:var(--shadow);
      border-radius:var(--radius);
    }

    .sidebar{
      padding:18px;
      position:sticky;
      top:22px;
      height:calc(100vh - 44px);
      display:grid;
      align-content:space-between;
      gap:18px;
    }

    .brandCard{
      padding:16px;
      border-radius:20px;
      border:1px solid rgba(255,255,255,.08);
      background:rgba(255,255,255,.04);
      display:flex;
      gap:14px;
      align-items:center;
    }

    .logoMark{
      width:62px;
      height:62px;
      border-radius:18px;
      display:grid;
      place-items:center;
      border:1px solid rgba(255,255,255,.10);
      background:linear-gradient(145deg, rgba(255,255,255,.12), rgba(255,255,255,.03));
      color:var(--accent);
      font-weight:800;
      font-size:22px;
      letter-spacing:-2px;
      flex:0 0 auto;
    }

    .brandText strong{
      display:block;
      font-size:1rem;
      letter-spacing:.10em;
      font-weight:700;
    }

    .brandText span{
      display:block;
      margin-top:4px;
      color:var(--muted);
      font-size:.78rem;
      letter-spacing:.10em;
      text-transform:uppercase;
    }

    .nav{ display:grid; gap:10px; }
    .navBtn{
      width:100%;
      border:1px solid rgba(255,255,255,.08);
      background:rgba(255,255,255,.04);
      color:var(--text);
      padding:14px 16px;
      border-radius:16px;
      text-align:left;
      font-weight:700;
      transition:.18s ease;
      display:flex;
      align-items:center;
      gap:10px;
    }
    .navBtn:hover,.navBtn.active{
      transform:translateX(3px);
      border-color:rgba(255,255,255,.16);
      background:linear-gradient(180deg, rgba(255,255,255,.08), rgba(255,255,255,.05));
    }
    .navBtn .icon{
      color:var(--accent);
      width:18px;
      text-align:center;
    }

    .sideBlock{
      padding:16px;
      border-radius:20px;
      border:1px solid rgba(255,255,255,.08);
      background:rgba(255,255,255,.04);
      display:grid;
      gap:12px;
    }
    .sideLabel{
      color:var(--muted);
      font-size:.78rem;
      letter-spacing:.10em;
      text-transform:uppercase;
    }
    .themeSelect{
      width:100%;
      padding:12px 14px;
      border-radius:14px;
      border:1px solid rgba(255,255,255,.10);
      background:rgba(4,7,12,.42);
      color:var(--text);
      outline:none;
    }
    .adminLink{
      display:inline-flex;
      align-items:center;
      justify-content:center;
      text-decoration:none;
      color:var(--text);
      font-weight:700;
      border-radius:14px;
      padding:12px 14px;
      border:1px solid rgba(255,255,255,.08);
      background:rgba(255,255,255,.04);
      transition:.18s ease;
    }
    .adminLink:hover{ transform:translateY(-1px); }

    .main{
      min-width:0;
      display:grid;
      gap:18px;
      align-content:start;
    }

    .topbar{
      padding:18px 22px;
      display:grid;
      grid-template-columns:minmax(0,1fr) auto;
      gap:18px;
      align-items:center;
      position:sticky;
      top:22px;
      z-index:10;
    }
    .topLeft{
      display:flex;
      align-items:center;
      gap:14px;
      min-width:0;
    }
    .menuBtn{
      width:46px;
      height:46px;
      border-radius:14px;
      display:grid;
      place-items:center;
      border:1px solid rgba(255,255,255,.08);
      background:rgba(255,255,255,.04);
      color:var(--text);
    }
    .titleWrap h1{
      margin:0;
      font-size:clamp(22px, 3vw, 34px);
      line-height:1.05;
      font-weight:600;
      letter-spacing:-.02em;
    }
    .titleWrap p{
      margin-top:6px;
      color:var(--muted);
      font-size:14px;
    }
    .topRight{
      display:flex;
      flex-wrap:wrap;
      gap:10px;
      justify-content:flex-end;
    }
    .pill{
      display:inline-flex;
      align-items:center;
      gap:8px;
      padding:10px 14px;
      border-radius:999px;
      background:rgba(255,255,255,.05);
      border:1px solid rgba(255,255,255,.08);
      color:var(--text);
      font-weight:700;
      min-height:44px;
    }
    .dot{
      width:10px;
      height:10px;
      border-radius:50%;
      background:var(--green);
      box-shadow:0 0 18px rgba(35,230,160,.65);
    }

    .hero{
      padding:24px;
      overflow:hidden;
      position:relative;
    }
    .hero::after{
      content:"";
      position:absolute;
      inset:auto -120px -120px auto;
      width:320px;
      height:320px;
      border-radius:50%;
      background:radial-gradient(circle, var(--accentGlow), transparent 65%);
      pointer-events:none;
    }
    .heroGrid{
      display:grid;
      grid-template-columns:1.35fr .95fr;
      gap:18px;
      align-items:stretch;
      position:relative;
      z-index:1;
    }
    .heroLeft{
      display:grid;
      gap:14px;
      align-content:center;
    }
    .eyebrow{
      color:var(--accent);
      text-transform:uppercase;
      letter-spacing:.16em;
      font-size:12px;
      font-weight:700;
    }
    .heroLeft h2{
      margin:0;
      font-size:clamp(30px, 5vw, 60px);
      line-height:.96;
      font-weight:300;
      letter-spacing:-.04em;
      max-width:14ch;
    }
    .heroLeft p{
      margin:0;
      color:var(--muted);
      line-height:1.7;
      max-width:64ch;
    }
    .heroRight{
      display:grid;
      gap:14px;
    }
    .heroWidget{
      padding:18px;
      border-radius:20px;
      border:1px solid rgba(255,255,255,.08);
      background:rgba(255,255,255,.04);
      display:grid;
      gap:8px;
    }
    .heroMeta{
      color:var(--muted);
      text-transform:uppercase;
      letter-spacing:.12em;
      font-size:12px;
      font-weight:700;
    }
    .clock{
      font-size:clamp(34px, 5vw, 68px);
      line-height:1;
      font-weight:800;
      letter-spacing:-.05em;
    }
    .date{ color:var(--muted); font-size:15px; }
    .flagLine{
      display:flex;
      align-items:center;
      gap:12px;
    }
    .flag{
      width:56px;
      height:38px;
      border-radius:12px;
      overflow:hidden;
      border:1px solid rgba(255,255,255,.12);
      background:rgba(255,255,255,.08);
      display:grid;
      place-items:center;
      flex:0 0 auto;
      box-shadow:0 0 0 1px rgba(255,255,255,.02) inset, 0 10px 24px rgba(0,0,0,.20);
    }
    .flag svg{ width:100%; height:100%; display:block; }

    .summaryGrid{
      display:grid;
      grid-template-columns:repeat(4,minmax(0,1fr));
      gap:18px;
    }

    .section{
      display:grid;
      gap:16px;
    }

    .sectionHead{
      display:grid;
      grid-template-columns:minmax(0,1fr) auto;
      gap:14px;
      align-items:end;
    }
    .sectionHead h2{
      margin:0;
      font-size:clamp(24px,3vw,34px);
      font-weight:600;
      letter-spacing:-.02em;
    }
    .sectionHead p{
      margin:0;
      max-width:58ch;
      text-align:right;
      color:var(--muted);
      line-height:1.6;
      font-size:14px;
    }

    .card{
      padding:18px;
      border-radius:22px;
      border:1px solid var(--line);
      background:linear-gradient(180deg, rgba(255,255,255,.06), rgba(255,255,255,.03));
      box-shadow:var(--shadow);
      display:grid;
      gap:14px;
      transition:.18s ease;
    }
    .card:hover{
      transform:translateY(-3px);
      border-color:var(--line2);
    }
    .cardHead{
      display:grid;
      grid-template-columns:minmax(0,1fr) auto;
      gap:12px;
      align-items:center;
    }
    .cardHead h3{
      margin:0;
      font-size:16px;
      font-weight:700;
      letter-spacing:.02em;
    }
    .badge{
      padding:7px 11px;
      border-radius:999px;
      background:rgba(255,255,255,.05);
      border:1px solid rgba(255,255,255,.08);
      font-size:11px;
      text-transform:uppercase;
      letter-spacing:.14em;
      font-weight:700;
      color:var(--accent);
      white-space:nowrap;
    }

    .summaryMain{
      display:flex;
      align-items:center;
      gap:12px;
    }
    .summaryMain strong{
      font-size:clamp(24px,4vw,36px);
      line-height:1;
      letter-spacing:-.03em;
    }
    .summarySub{
      color:var(--muted);
      font-size:14px;
      line-height:1.5;
      margin:0;
    }
    .statusLed{
      width:12px;
      height:12px;
      border-radius:50%;
      background:var(--green);
      box-shadow:0 0 18px rgba(255,255,255,.25);
      flex:0 0 auto;
    }

    .countryGrid{
      display:grid;
      grid-template-columns:repeat(5,minmax(0,1fr));
      gap:14px;
    }
    .countryBtn{
      padding:14px;
      border-radius:18px;
      border:1px solid rgba(255,255,255,.08);
      background:rgba(255,255,255,.04);
      color:var(--text);
      display:grid;
      gap:10px;
      text-align:left;
      transition:.18s ease;
      min-height:190px;
      cursor:pointer;
    }
    .countryBtn:hover,.countryBtn.active{
      transform:translateY(-3px);
      border-color:rgba(255,255,255,.16);
      background:linear-gradient(180deg, rgba(255,255,255,.08), rgba(255,255,255,.05));
    }
    .countryTop{
      display:flex;
      align-items:center;
      gap:10px;
    }
    .countryTop strong{
      display:block;
      font-size:15px;
      font-weight:700;
    }
    .countryTop span{
      display:block;
      margin-top:2px;
      color:var(--muted);
      font-size:12px;
    }
    .countryMeta{
      display:grid;
      gap:5px;
      color:var(--text);
      font-size:12px;
    }

    .financeGrid{
      display:grid;
      grid-template-columns:repeat(4,minmax(0,1fr));
      gap:18px;
    }
    .financeWide{ grid-column:span 2; }
    .metricGrid2{
      display:grid;
      grid-template-columns:repeat(2,minmax(0,1fr));
      gap:14px;
    }
    .metricStack{
      display:grid;
      gap:8px;
      align-content:start;
    }
    .metricLabel{
      color:var(--muted);
      text-transform:uppercase;
      letter-spacing:.12em;
      font-size:12px;
      font-weight:700;
    }
    .metricValue{
      font-size:clamp(26px,4vw,38px);
      line-height:1;
      letter-spacing:-.03em;
      font-weight:800;
      margin:0;
    }
    .metricNote{
      color:var(--muted);
      font-size:14px;
      line-height:1.5;
    }

    .deviceGrid{
      display:grid;
      grid-template-columns:repeat(6,minmax(0,1fr));
      gap:18px;
    }
    .networkGrid{
      display:grid;
      grid-template-columns:repeat(3,minmax(0,1fr));
      gap:18px;
    }

    .gaugeWrap{
      position:relative;
      width:160px;
      max-width:100%;
      margin:0 auto;
    }
    .gaugeWrap svg{
      width:100%;
      height:auto;
      transform:rotate(-90deg);
    }
    .gaugeTrack,.gaugeFill{
      fill:none;
      stroke-width:8;
      stroke-linecap:round;
    }
    .gaugeTrack{ stroke:rgba(255,255,255,.08); }
    .gaugeFill{
      stroke:var(--accent);
      stroke-dasharray:301.6;
      stroke-dashoffset:301.6;
      transition:stroke-dashoffset .5s ease;
    }
    .gaugeCenter{
      position:absolute;
      inset:0;
      display:grid;
      place-items:center;
      align-content:center;
      text-align:center;
    }
    .gaugeCenter strong{ font-size:18px; line-height:1; }
    .gaugeCenter span{ margin-top:6px; color:var(--muted); font-size:12px; }

    .list{ display:grid; gap:0; }
    .row{
      display:grid;
      grid-template-columns:minmax(0,1fr) auto;
      gap:12px;
      padding:11px 0;
      border-bottom:1px solid rgba(255,255,255,.06);
    }
    .row:last-child{ border-bottom:none; padding-bottom:0; }
    .row span{ color:var(--muted); font-size:14px; }
    .row strong{ font-size:14px; text-align:right; word-break:break-word; }

    .progressStack{ display:grid; gap:14px; }
    .progressItem{ display:grid; gap:8px; }
    .progressTop{
      display:flex;
      align-items:center;
      justify-content:space-between;
      gap:12px;
      font-size:14px;
    }
    .progressTop span:first-child{ color:var(--muted); }
    .bar{
      height:12px;
      border-radius:999px;
      background:rgba(255,255,255,.07);
      border:1px solid rgba(255,255,255,.08);
      overflow:hidden;
    }
    .fill{
      height:100%;
      width:0;
      border-radius:inherit;
      background:linear-gradient(90deg, var(--accent), rgba(255,255,255,.8));
      transition:width .6s ease;
    }

    .footer{
      padding:18px 22px;
      display:grid;
      grid-template-columns:minmax(0,1fr) auto;
      gap:16px;
      align-items:center;
    }
    .footerLeft,.footerRight{ display:grid; gap:6px; }
    .footerLeft span,.footerRight span{
      color:var(--muted);
      font-size:12px;
      line-height:1.5;
    }
    .footerRight{ justify-items:end; }

    .toastWrap{
      position:fixed;
      right:16px;
      bottom:16px;
      z-index:50;
      display:grid;
      gap:10px;
      width:min(360px, calc(100vw - 2rem));
    }
    .toast{
      padding:14px 16px;
      animation:toastIn .3s ease;
    }

    .loading{
      position:fixed;
      inset:0;
      background:rgba(4,7,12,.94);
      backdrop-filter:blur(16px);
      -webkit-backdrop-filter:blur(16px);
      display:grid;
      place-items:center;
      z-index:90;
      transition:opacity .32s ease;
    }
    .loadingPanel{
      width:min(90vw, 400px);
      padding:28px;
      text-align:center;
      display:grid;
      gap:14px;
    }
    .loadingLogo{
      width:84px;
      height:84px;
      margin:0 auto;
      border-radius:22px;
      display:grid;
      place-items:center;
      color:var(--accent);
      border:1px solid rgba(255,255,255,.10);
      background:linear-gradient(145deg, rgba(255,255,255,.12), rgba(255,255,255,.03));
      font-size:30px;
      font-weight:800;
      letter-spacing:-2px;
      animation:loadingPulse 1.4s ease-in-out infinite;
    }
    .loadingTitle{
      font-size:26px;
      font-weight:300;
      letter-spacing:.14em;
      text-transform:uppercase;
    }
    .loadingSub{
      color:var(--muted);
      text-transform:uppercase;
      letter-spacing:.12em;
      font-size:12px;
    }
    .loadTrack{
      height:12px;
      border-radius:999px;
      overflow:hidden;
      background:rgba(255,255,255,.07);
      border:1px solid rgba(255,255,255,.08);
    }
    .loadFill{
      width:0;
      height:100%;
      border-radius:inherit;
      background:linear-gradient(90deg, var(--accent), var(--green));
      transition:width .12s linear;
    }

    .countryFlag{
      width:58px;
      height:40px;
      border-radius:12px;
      display:grid;
      place-items:center;
      border:1px solid rgba(255,255,255,.12);
      background:rgba(255,255,255,.06);
      flex:0 0 auto;
      overflow:hidden;
      box-shadow:0 0 0 1px rgba(255,255,255,.02) inset, 0 10px 24px rgba(0,0,0,.18);
    }
    .countryFlag svg{ width:100%; height:100%; display:block; }

    .smallMuted{ color:var(--muted); font-size:12px; line-height:1.4; }
    .sectionSpacer{ height:4px; }

    @keyframes rise{
      0%{ transform:translateY(0) scale(.8); opacity:0; }
      10%{ opacity:.24; }
      100%{ transform:translateY(-110vh) scale(1.2); opacity:0; }
    }
    @keyframes floatOrbA{
      0%,100%{ transform:translate(0,0) scale(1); }
      50%{ transform:translate(20px,16px) scale(1.04); }
    }
    @keyframes floatOrbB{
      0%,100%{ transform:translate(0,0) scale(1); }
      50%{ transform:translate(-18px,-12px) scale(1.06); }
    }
    @keyframes loadingPulse{
      0%,100%{ transform:scale(1); box-shadow:0 0 0 rgba(78,161,255,0); }
      50%{ transform:scale(1.04); box-shadow:0 0 36px rgba(78,161,255,.16); }
    }
    @keyframes toastIn{
      from{ transform:translateY(8px); opacity:0; }
      to{ transform:translateY(0); opacity:1; }
    }

    @media (max-width: 1280px){
      .shell{ grid-template-columns:1fr; }
      .sidebar{ position:relative; top:auto; height:auto; }
      .summaryGrid,.financeGrid,.deviceGrid,.networkGrid,.countryGrid{ grid-template-columns:repeat(2,minmax(0,1fr)); }
      .financeWide{ grid-column:span 2; }
    }
    @media (max-width: 820px){
      .topbar,.footer,.sectionHead,.heroGrid{ grid-template-columns:1fr; }
      .topRight,.footerRight,.sectionHead p{ justify-self:start; text-align:left; }
      .summaryGrid,.financeGrid,.deviceGrid,.networkGrid,.countryGrid{ grid-template-columns:1fr; }
      .financeWide{ grid-column:span 1; }
      .heroLeft h2{ max-width:none; }
    }
  </style>
</head>
<body>
  <div class="bg-grid"></div>
  <div class="particles" id="particles"></div>

  <div class="loading" id="loading">
    <div class="loadingPanel panel">
      <div class="loadingLogo">CL</div>
      <div class="loadingTitle">CYNCNLEAP</div>
      <div class="loadingSub">From Curiosity to Creation</div>
      <div class="loadTrack"><div class="loadFill" id="loadFill"></div></div>
      <div class="smallMuted" id="loadText">Booting smart portal...</div>
    </div>
  </div>

  <div class="wrap">
    <div class="shell">
      <aside class="sidebar">
        <div class="sideTop">
          <div class="brandCard">
            <div class="logoMark">CL</div>
            <div class="brandText">
              <strong>CYNCNLEAP</strong>
              <span>Smart Information Hub</span>
            </div>
          </div>

          <div class="sectionSpacer"></div>

          <div class="nav">
            <button class="navBtn active" data-target="hero"><span class="icon">⌂</span>Dashboard</button>
            <button class="navBtn" data-target="finance"><span class="icon">◈</span>Finance</button>
            <button class="navBtn" data-target="device"><span class="icon">⟡</span>Device</button>
            <button class="navBtn" data-target="network"><span class="icon">⌁</span>Network</button>
            <button class="navBtn" data-target="countries"><span class="icon">🌍</span>Countries</button>
            <button class="navBtn" data-target="about"><span class="icon">ℹ</span>About</button>
          </div>
        </div>

        <div class="sideBlock">
          <div class="sideLabel">Theme Manager</div>
          <select id="themeSelect" class="themeSelect">
            <option value="dark">Dark</option>
            <option value="blue">Blue</option>
            <option value="green">Green</option>
            <option value="purple">Purple</option>
            <option value="gold">Gold</option>
            <option value="cyber">Cyber</option>
            <option value="ocean">Ocean</option>
            <option value="corporate">Corporate</option>
          </select>
          <a class="adminLink" href="/admin">Open Read-only Diagnostics</a>
          <div class="smallMuted">Offline-only dashboard. Connect to <b>CYNCNLEAP</b> and open <b>192.168.4.1</b>.</div>
        </div>
      </aside>

      <main class="main">
        <header class="topbar panel">
          <div class="topLeft">
            <button class="menuBtn" aria-label="menu">☰</button>
            <div class="titleWrap">
              <h1>Global Smart Information Hub</h1>
              <p>Premium offline financial dashboard for client presentations</p>
            </div>
          </div>
          <div class="topRight">
            <div class="pill"><span class="dot"></span><span id="portalState">Portal Live</span></div>
            <div class="pill">Clients: <span id="topClients">0</span></div>
            <div class="pill">Heap: <span id="topHeap">--</span></div>
          </div>
        </header>

        <section id="hero" class="hero panel">
          <div class="heroGrid">
            <div class="heroLeft">
              <div class="eyebrow">CYNCNLEAP • Smart Information Hub</div>
              <h2>Global Financial Intelligence Portal</h2>
              <p>
                A premium offline dashboard that shows country-specific market times, USD exchange rate, gold rate,
                and embedded device diagnostics from the NodeMCU hotspot.
              </p>
            </div>

            <div class="heroRight">
              <div class="heroWidget">
                <div class="heroMeta">Selected Country</div>
                <div class="flagLine">
                  <div class="flag" id="heroFlag"><svg viewBox="0 0 72 48" xmlns="http://www.w3.org/2000/svg" aria-hidden="true"><rect width="72" height="48" fill="#0f172a"></rect></svg></div>
                  <div>
                    <div class="clock" id="heroClock">--:--:--</div>
                    <div class="date" id="heroDate">Loading...</div>
                  </div>
                </div>
              </div>

              <div class="heroWidget">
                <div class="heroMeta">Market Status</div>
                <div class="summaryMain"><span id="marketLed" class="statusLed"></span><strong id="marketState">--</strong></div>
                <p class="summarySub" id="marketCountdown">Countdown: --</p>
              </div>
            </div>
          </div>
        </section>

        <section class="card" style="margin-bottom:16px;border-left:4px solid var(--accent);padding:18px">
          <h3 style="margin:0 0 8px">GLOBAL FINANCIAL INTELLIGENCE</h3>
          <p>OFFLINE SNAPSHOT | FX: 09 Dec 2026 | Gold: 08 Dec 2026</p>
          <p>Gold benchmark: USD 3,781.66 per troy ounce. All country gold values are calculated per gram, excluding taxes, premiums and making charges. Source labels from the original demo: ECB via Quick Trend Insights (FX); gold-api.com via Quick Trend Insights (gold). Historical values are unverified and are not investment advice.</p>
          <p>Market status is an indicative weekday schedule, not a live exchange feed; holidays, daylight-saving changes and intraday breaks are not included.</p>
          <label for="usdAmount">Currency calculator (USD)</label>
          <input id="usdAmount" type="number" min="0" max="1000000000" value="100" style="padding:10px;border-radius:8px;max-width:130px;color:#111;background:#fff">
          <strong id="conversionResult" style="display:block;margin-top:10px">--</strong>
        </section>
        <section class="summaryGrid">
          <article class="card">
            <div class="cardHead"><h3>USD Exchange Rate</h3><span class="badge">FX</span></div>
            <div class="summaryMain"><strong id="usdSummary">--</strong></div>
            <p class="summarySub" id="currencyMeta">Selected country currency visibility</p>
          </article>
          <article class="card">
            <div class="cardHead"><h3>24K Gold / gram</h3><span class="badge">METAL</span></div>
            <div class="summaryMain"><strong id="goldSummary">--</strong></div>
            <p class="summarySub" id="goldMeta">Benchmark commodity view</p>
          </article>
          <article class="card">
            <div class="cardHead"><h3>Free Heap</h3><span id="heapBadge" class="badge">Healthy</span></div>
            <div class="summaryMain"><strong id="heapSummary">--</strong></div>
            <p class="summarySub">Live memory availability</p>
          </article>
          <article class="card">
            <div class="cardHead"><h3>Connected Clients</h3><span id="wifiBadge" class="badge">Hotspot</span></div>
            <div class="summaryMain"><strong id="clientsSummary">--</strong></div>
            <p class="summarySub">Devices on CYNCNLEAP access point</p>
          </article>
        </section>

        <section id="finance" class="section">
          <div class="sectionHead">
            <div>
              <span class="eyebrow">Financial Dashboard</span>
              <h2>Country Market Intelligence</h2>
            </div>
            <p>Each country card uses its own UTC offset, so every country displays a different local time and a separate market countdown.</p>
          </div>
          <div id="countryGrid" class="countryGrid"></div>
        </section>

        <section id="countries" class="section">
          <div class="sectionHead">
            <div>
              <span class="eyebrow">Selected Country</span>
              <h2>Country Details</h2>
            </div>
            <p id="selectedCountryMeta">Choose a country card above to update the dashboard.</p>
          </div>

          <div class="financeGrid">
            <article class="card financeWide">
              <div class="cardHead"><h3>Market Overview</h3><span class="badge" id="selectedBadge">LIVE</span></div>
              <div class="metricGrid2">
                <div class="metricStack">
                  <span class="metricLabel">Country</span>
                  <div style="display:flex;align-items:center;gap:12px;flex-wrap:wrap;">
                    <div class="countryFlag" id="selectedFlag"><svg viewBox="0 0 72 48" xmlns="http://www.w3.org/2000/svg" aria-hidden="true"><rect width="72" height="48" fill="#0f172a"></rect></svg></div>
                    <strong id="selectedName" class="metricValue">--</strong>
                  </div>
                </div>
                <div class="metricStack">
                  <span class="metricLabel">Local Time</span>
                  <strong id="selectedTime" class="metricValue">--:--:--</strong>
                </div>
                <div class="metricStack">
                  <span class="metricLabel">Stock Market</span>
                  <strong id="selectedMarket" class="metricValue">--</strong>
                </div>
                <div class="metricStack">
                  <span class="metricLabel">Timezone</span>
                  <strong id="selectedTz" class="metricValue">--</strong>
                </div>
                <div class="metricStack">
                  <span class="metricLabel">USD Exchange</span>
                  <strong id="selectedUsd" class="metricValue">--</strong>
                </div>
                <div class="metricStack">
                  <span class="metricLabel">24K / 22K Gold per gram</span>
                  <strong id="selectedGold" class="metricValue">--</strong>
                </div>
              </div>
            </article>

            <article class="card">
              <div class="cardHead"><h3>Open / Close</h3><span class="badge">MARKET</span></div>
              <div class="list">
                <div class="row"><span>Open Time</span><strong id="selectedOpen">--</strong></div>
                <div class="row"><span>Close Time</span><strong id="selectedClose">--</strong></div>
                <div class="row"><span>Status</span><strong id="selectedState">--</strong></div>
                <div class="row"><span>Countdown</span><strong id="selectedCountdown">--</strong></div>
              </div>
            </article>

            <article class="card">
              <div class="cardHead"><h3>Notes</h3><span class="badge">INFO</span></div>
              <div class="smallMuted" id="selectedNote">--</div>
            </article>
          </div>
        </section>

        <section id="device" class="section">
          <div class="sectionHead">
            <div>
              <span class="eyebrow">Embedded Dashboard</span>
              <h2>ESP8266 Device Diagnostics</h2>
            </div>
            <p>Live firmware diagnostics with SVG gauges, animated counters, progress bars, and professional engineering widgets.</p>
          </div>

          <div class="deviceGrid">
            <article class="card">
              <div class="cardHead"><h3>CPU Frequency</h3><span class="badge">CPU</span></div>
              <div class="gaugeWrap">
                <svg viewBox="0 0 120 120" aria-hidden="true">
                  <circle class="gaugeTrack" cx="60" cy="60" r="48"></circle>
                  <circle class="gaugeFill" id="cpuGauge" cx="60" cy="60" r="48"></circle>
                </svg>
                <div class="gaugeCenter"><strong id="cpuValue">--</strong><span>MHz</span></div>
              </div>
            </article>

            <article class="card">
              <div class="cardHead"><h3>Free Heap</h3><span class="badge">RAM</span></div>
              <div class="progressStack">
                <div class="progressItem">
                  <div class="progressTop"><span id="heapLabel">Heap</span><strong id="heapValue">--</strong></div>
                  <div class="bar"><div class="fill" id="heapBar"></div></div>
                </div>
                <div class="smallMuted">Heap usage is updated from the live ESP8266 API.</div>
              </div>
            </article>

            <article class="card">
              <div class="cardHead"><h3>Flash / Sketch</h3><span class="badge">FLASH</span></div>
              <div class="list">
                <div class="row"><span>Flash Size</span><strong id="flashValue">--</strong></div>
                <div class="row"><span>Sketch Size</span><strong id="sketchValue">--</strong></div>
                <div class="row"><span>Free Sketch</span><strong id="freeSketchValue">--</strong></div>
              </div>
            </article>

            <article class="card">
              <div class="cardHead"><h3>Chip</h3><span class="badge">MCU</span></div>
              <div class="metricGrid2">
                <div class="metricStack">
                  <span class="metricLabel">Chip model</span>
                  <strong id="chipValue" class="metricValue">--</strong>
                </div>
                <div class="metricStack">
                  <span class="metricLabel">Reset Reason</span>
                  <strong id="resetValue" class="metricValue">--</strong>
                </div>
              </div>
            </article>

            <article class="card">
              <div class="cardHead"><h3>Uptime</h3><span class="badge">RUN</span></div>
              <div class="metricStack">
                <span class="metricLabel">System Uptime</span>
                <strong id="uptimeValue" class="metricValue">--</strong>
              </div>
            </article>

            <article class="card">
              <div class="cardHead"><h3>Browser Snapshot</h3><span class="badge">CLIENT</span></div>
              <div class="list">
                <div class="row"><span>Browser</span><strong id="browserValue">--</strong></div>
                <div class="row"><span>Language</span><strong id="langValue">--</strong></div>
                <div class="row"><span>Resolution</span><strong id="resolutionValue">--</strong></div>
                <div class="row"><span>Color Mode</span><strong id="colorModeValue">--</strong></div>
              </div>
            </article>
          </div>
        </section>

        <section id="network" class="section">
          <div class="sectionHead">
            <div>
              <span class="eyebrow">Network Dashboard</span>
              <h2>Hotspot & Access Point</h2>
            </div>
            <p>The device creates its own hotspot and captive portal. This section shows live AP diagnostics and connected client count.</p>
          </div>

          <div class="networkGrid">
            <article class="card">
              <div class="cardHead"><h3>WiFi Status</h3><span class="badge">AP</span></div>
              <div class="list">
                <div class="row"><span>SSID</span><strong id="wifiSsid">--</strong></div>
                <div class="row"><span>IP Address</span><strong id="wifiIp">--</strong></div>
                <div class="row"><span>Channel</span><strong id="wifiChannel">--</strong></div>
                <div class="row"><span>Clients</span><strong id="wifiClients">--</strong></div>
              </div>
            </article>

            <article class="card">
              <div class="cardHead"><h3>AP Details</h3><span class="badge">INFO</span></div>
              <div class="list">
                <div class="row"><span>Security</span><strong id="wifiSecurity">--</strong></div>
                <div class="row"><span>Gateway</span><strong id="wifiGateway">--</strong></div>
                <div class="row"><span>Subnet</span><strong id="wifiSubnet">--</strong></div>
                <div class="row"><span>Power</span><strong id="wifiPower">--</strong></div>
              </div>
            </article>

            <article class="card">
              <div class="cardHead"><h3>Portal</h3><span class="badge">AUTO</span></div>
              <div class="summaryMain"><span id="portalLed" class="statusLed"></span><strong id="portalText">Live</strong></div>
              <p class="summarySub">Captive portal redirects supported for common mobile and desktop probes.</p>
            </article>
          </div>
        </section>

        <section id="about" class="section">
          <div class="sectionHead">
            <div>
              <span class="eyebrow">About</span>
              <h2>CYNCNLEAP Smart Information Hub</h2>
            </div>
            <p>This is a single-file firmware demo built for professional STEM presentation, networking, and embedded systems showcases.</p>
          </div>

          <div class="footer panel">
            <div class="footerLeft">
              <strong>CYNCNLEAP</strong>
              <span>Embedded Intelligence • IoT • Robotics • AI • Made in India</span>
              <span>NodeMCU ESP8266 • Hotspot • Captive Portal • Offline Dashboard</span>
            </div>
            <div class="footerRight">
              <strong id="footerState">Ready</strong>
              <span id="footerVersion">Firmware 3.0.1</span>
            </div>
          </div>
        </section>
      </main>
    </div>
  </div>

  <div class="toastWrap" id="toastWrap" aria-live="polite" aria-atomic="true"></div>

<script>
(() => {
  'use strict';

  const THEMES = ['dark','blue','green','purple','gold','cyber','ocean','corporate'];

  function readPreference(key, fallback) {
    try { return localStorage.getItem(key) || fallback; } catch (_) { return fallback; }
  }
  function writePreference(key, value) {
    try { localStorage.setItem(key, value); } catch (_) {}
  }
  const state = {
    theme: readPreference('cync_theme', 'dark'),
    selectedCountry: readPreference('cync_country', 'IN'),
    dashboard: null,
    status: null,
    wifi: null,
    pollTimer: null
  };

  const el = {};

  function byId(id){ return document.getElementById(id); }

  function cache() {
    el.loading = byId('loading');
    el.loadFill = byId('loadFill');
    el.loadText = byId('loadText');
    el.themeSelect = byId('themeSelect');
    el.countryGrid = byId('countryGrid');
    el.heroClock = byId('heroClock');
    el.heroDate = byId('heroDate');
    el.heroFlag = byId('heroFlag');
    el.selectedFlag = byId('selectedFlag');
    el.portalState = byId('portalState');
    el.portalText = byId('portalText');
    el.portalLed = byId('portalLed');
    el.marketState = byId('marketState');
    el.marketLed = byId('marketLed');
    el.marketCountdown = byId('marketCountdown');
    el.usdSummary = byId('usdSummary');
    el.goldSummary = byId('goldSummary');
    el.currencyMeta = byId('currencyMeta');
    el.goldMeta = byId('goldMeta');
    el.heapSummary = byId('heapSummary');
    el.clientsSummary = byId('clientsSummary');
    el.heapBadge = byId('heapBadge');
    el.wifiBadge = byId('wifiBadge');
    el.topClients = byId('topClients');
    el.topHeap = byId('topHeap');
    el.selectedCountryMeta = byId('selectedCountryMeta');
    el.selectedBadge = byId('selectedBadge');
    el.selectedName = byId('selectedName');
    el.selectedTime = byId('selectedTime');
    el.selectedMarket = byId('selectedMarket');
    el.selectedTz = byId('selectedTz');
    el.selectedUsd = byId('selectedUsd');
    el.selectedGold = byId('selectedGold');
    el.selectedOpen = byId('selectedOpen');
    el.selectedClose = byId('selectedClose');
    el.selectedState = byId('selectedState');
    el.selectedCountdown = byId('selectedCountdown');
    el.selectedNote = byId('selectedNote');
    el.selectedState = byId('selectedState');
    el.selectedBadge = byId('selectedBadge');
    el.cpuValue = byId('cpuValue');
    el.cpuGauge = byId('cpuGauge');
    el.heapValue = byId('heapValue');
    el.heapBar = byId('heapBar');
    el.flashValue = byId('flashValue');
    el.sketchValue = byId('sketchValue');
    el.freeSketchValue = byId('freeSketchValue');
    el.chipValue = byId('chipValue');
    el.resetValue = byId('resetValue');
    el.uptimeValue = byId('uptimeValue');
    el.browserValue = byId('browserValue');
    el.langValue = byId('langValue');
    el.resolutionValue = byId('resolutionValue');
    el.colorModeValue = byId('colorModeValue');
    el.wifiSsid = byId('wifiSsid');
    el.wifiIp = byId('wifiIp');
    el.wifiChannel = byId('wifiChannel');
    el.wifiClients = byId('wifiClients');
    el.wifiSecurity = byId('wifiSecurity');
    el.wifiGateway = byId('wifiGateway');
    el.wifiSubnet = byId('wifiSubnet');
    el.wifiPower = byId('wifiPower');
    el.footerState = byId('footerState');
    el.footerVersion = byId('footerVersion');
    el.toastWrap = byId('toastWrap');
    el.browserDate = byId('browserDate');
    el.navButtons = Array.from(document.querySelectorAll('.navBtn'));
  }

  function pad(n){ return String(n).padStart(2, '0'); }

  function utcShiftedDate(offsetMin) {
    return new Date(Date.now() + offsetMin * 60000);
  }

  function formatLocalTime(offsetMin) {
    const d = utcShiftedDate(offsetMin);
    return `${pad(d.getUTCHours())}:${pad(d.getUTCMinutes())}:${pad(d.getUTCSeconds())}`;
  }

  function formatLocalDate(offsetMin) {
    const d = utcShiftedDate(offsetMin);
    const days = ['Sunday','Monday','Tuesday','Wednesday','Thursday','Friday','Saturday'];
    const months = ['January','February','March','April','May','June','July','August','September','October','November','December'];
    return `${days[d.getUTCDay()]}, ${d.getUTCDate()} ${months[d.getUTCMonth()]} ${d.getUTCFullYear()}`;
  }

  function parseMinuteToText(minuteValue) {
    return `${pad(Math.floor(minuteValue / 60))}:${pad(minuteValue % 60)}`;
  }

  function countdownText(ms) {
    if (ms < 0) ms = 0;
    const total = Math.floor(ms / 1000);
    const days = Math.floor(total / 86400);
    const hours = Math.floor((total % 86400) / 3600);
    const mins = Math.floor((total % 3600) / 60);
    const secs = total % 60;
    if (days > 0) return `${days}d ${pad(hours)}:${pad(mins)}:${pad(secs)}`;
    return `${pad(hours)}:${pad(mins)}:${pad(secs)}`;
  }

  function marketState(country) {
    const local = utcShiftedDate(country.utcOffsetMinutes);
    const y = local.getUTCFullYear();
    const m = local.getUTCMonth();
    const d = local.getUTCDate();
    const currentMinutes = local.getUTCHours() * 60 + local.getUTCMinutes();

    const openMin = country.openMinute;
    const closeMin = country.closeMinute;

    const openMs = Date.UTC(y, m, d, Math.floor(openMin / 60), openMin % 60, 0, 0);
    const closeMs = Date.UTC(y, m, d, Math.floor(closeMin / 60), closeMin % 60, 0, 0);
    const nowMs = Date.UTC(y, m, d, local.getUTCHours(), local.getUTCMinutes(), local.getUTCSeconds(), local.getUTCMilliseconds());

    const weekday = local.getUTCDay() !== 0 && local.getUTCDay() !== 6;
    const openNow = weekday && currentMinutes >= openMin && currentMinutes < closeMin;
    let nextOpenMs = openMs;
    let nextCloseMs = closeMs;

    if (currentMinutes < openMin) {
      nextOpenMs = openMs;
      nextCloseMs = closeMs;
    } else if (currentMinutes >= closeMin) {
      const tomorrow = Date.UTC(y, m, d + 1, Math.floor(openMin / 60), openMin % 60, 0, 0);
      nextOpenMs = tomorrow;
      nextCloseMs = Date.UTC(y, m, d + 1, Math.floor(closeMin / 60), closeMin % 60, 0, 0);
    }

    while ([0,6].includes(new Date(nextOpenMs).getUTCDay())) nextOpenMs += 86400000;
    return {
      openNow,
      nowMs,
      openMs,
      closeMs,
      nextOpenMs,
      nextCloseMs,
      localTime: `${pad(local.getUTCHours())}:${pad(local.getUTCMinutes())}:${pad(local.getUTCSeconds())}`,
      localDate: formatLocalDate(country.utcOffsetMinutes),
      countdown: openNow ? countdownText(closeMs - nowMs) : countdownText(nextOpenMs - nowMs),
      badge: openNow ? 'OPEN' : 'CLOSED'
    };
  }

  function showToast(message) {
    const node = document.createElement('div');
    node.className = 'toast panel';
    node.textContent = message;
    el.toastWrap.appendChild(node);
    setTimeout(() => node.remove(), 2400);
  }

  function applyTheme(theme, notify = true) {
    if (!THEMES.includes(theme)) theme = 'dark';
    state.theme = theme;
    document.documentElement.setAttribute('data-theme', theme);
    el.themeSelect.value = theme;
    writePreference('cync_theme', theme);
    if (notify) showToast(`Theme set to ${theme.toUpperCase()}`);
  }

  function flagSvg(code) {
    const c = String(code || '').toUpperCase();
    const svg = (content) => `<svg viewBox="0 0 72 48" xmlns="http://www.w3.org/2000/svg" role="img" aria-hidden="true">${content}</svg>`;

    switch (c) {
      case 'IN':
        return svg(`
          <rect width="72" height="16" fill="#FF9933"></rect>
          <rect y="16" width="72" height="16" fill="#FFFFFF"></rect>
          <rect y="32" width="72" height="16" fill="#138808"></rect>
          <circle cx="36" cy="24" r="6.8" fill="none" stroke="#1A3C8B" stroke-width="1.6"></circle>
          <circle cx="36" cy="24" r="1.6" fill="#1A3C8B"></circle>
        `);
      case 'US':
        return svg(`
          <rect width="72" height="48" fill="#FFFFFF"></rect>
          <g>
            <rect y="0" width="72" height="3.7" fill="#B22234"></rect>
            <rect y="7.4" width="72" height="3.7" fill="#B22234"></rect>
            <rect y="14.8" width="72" height="3.7" fill="#B22234"></rect>
            <rect y="22.2" width="72" height="3.7" fill="#B22234"></rect>
            <rect y="29.6" width="72" height="3.7" fill="#B22234"></rect>
            <rect y="37.0" width="72" height="3.7" fill="#B22234"></rect>
            <rect y="44.4" width="72" height="3.6" fill="#B22234"></rect>
          </g>
          <rect width="31" height="26" fill="#3C3B6E"></rect>
          <circle cx="5" cy="5" r="1" fill="#fff"></circle>
          <circle cx="10" cy="5" r="1" fill="#fff"></circle>
          <circle cx="15" cy="5" r="1" fill="#fff"></circle>
          <circle cx="20" cy="5" r="1" fill="#fff"></circle>
          <circle cx="25" cy="5" r="1" fill="#fff"></circle>
          <circle cx="7.5" cy="10" r="1" fill="#fff"></circle>
          <circle cx="12.5" cy="10" r="1" fill="#fff"></circle>
          <circle cx="17.5" cy="10" r="1" fill="#fff"></circle>
          <circle cx="22.5" cy="10" r="1" fill="#fff"></circle>
          <circle cx="27.5" cy="10" r="1" fill="#fff"></circle>
          <circle cx="5" cy="15" r="1" fill="#fff"></circle>
          <circle cx="10" cy="15" r="1" fill="#fff"></circle>
          <circle cx="15" cy="15" r="1" fill="#fff"></circle>
          <circle cx="20" cy="15" r="1" fill="#fff"></circle>
          <circle cx="25" cy="15" r="1" fill="#fff"></circle>
        `);
      case 'UK':
        return svg(`
          <rect width="72" height="48" fill="#012169"></rect>
          <path d="M0 0L72 48M72 0L0 48" stroke="#FFFFFF" stroke-width="11"></path>
          <path d="M0 0L72 48M72 0L0 48" stroke="#C8102E" stroke-width="6"></path>
          <rect x="30" width="12" height="48" fill="#FFFFFF"></rect>
          <rect y="18" width="72" height="12" fill="#FFFFFF"></rect>
          <rect x="33" width="6" height="48" fill="#C8102E"></rect>
          <rect y="21" width="72" height="6" fill="#C8102E"></rect>
        `);
      case 'DE':
        return svg(`
          <rect width="72" height="16" fill="#000000"></rect>
          <rect y="16" width="72" height="16" fill="#DD0000"></rect>
          <rect y="32" width="72" height="16" fill="#FFCE00"></rect>
        `);
      case 'JP':
        return svg(`
          <rect width="72" height="48" fill="#FFFFFF"></rect>
          <circle cx="36" cy="24" r="12" fill="#BC002D"></circle>
        `);
      case 'AE':
        return svg(`
          <rect width="72" height="48" fill="#FFFFFF"></rect>
          <rect x="18" width="54" height="16" fill="#00732F"></rect>
          <rect x="18" y="16" width="54" height="16" fill="#FFFFFF"></rect>
          <rect x="18" y="32" width="54" height="16" fill="#000000"></rect>
          <rect width="18" height="48" fill="#FF0000"></rect>
        `);
      case 'SG':
        return svg(`
          <rect width="72" height="24" fill="#EF3340"></rect>
          <rect y="24" width="72" height="24" fill="#FFFFFF"></rect>
          <circle cx="19" cy="14" r="6" fill="#FFFFFF"></circle>
          <circle cx="21" cy="14" r="4.5" fill="#EF3340"></circle>
          <circle cx="28" cy="12" r="1.3" fill="#FFFFFF"></circle>
          <circle cx="31" cy="14" r="1.3" fill="#FFFFFF"></circle>
          <circle cx="28" cy="16" r="1.3" fill="#FFFFFF"></circle>
        `);
      case 'AU':
        return svg(`
          <rect width="72" height="48" fill="#012169"></rect>
          <circle cx="52" cy="30" r="5.5" fill="#FFFFFF"></circle>
          <circle cx="52" cy="30" r="2.5" fill="#012169"></circle>
          <path d="M8 8 L12 16 L20 16 L14 21 L16 29 L8 24 L0 29 L2 21 L-4 16 L4 16 Z" transform="translate(14 8)" fill="#FFFFFF"></path>
          <path d="M18 4h18v12H18z" fill="#C8102E" opacity="0.95"></path>
        `);
      case 'CA':
        return svg(`
          <rect width="72" height="48" fill="#FFFFFF"></rect>
          <rect width="18" height="48" fill="#D80621"></rect>
          <rect x="54" width="18" height="48" fill="#D80621"></rect>
          <path d="M36 12 L40 21 L48 18 L44 26 L50 33 L41 32 L36 40 L31 32 L22 33 L28 26 L24 18 L32 21 Z" fill="#D80621"></path>
        `);
      case 'FR':
        return svg(`
          <rect width="24" height="48" fill="#0055A4"></rect>
          <rect x="24" width="24" height="48" fill="#FFFFFF"></rect>
          <rect x="48" width="24" height="48" fill="#EF4135"></rect>
        `);
      default:
        return svg(`
          <rect width="72" height="48" rx="10" fill="#0f172a"></rect>
          <text x="36" y="29" text-anchor="middle" fill="#eef4ff" font-size="16" font-family="Arial, sans-serif">GL</text>
        `);
    }
  }

  function setFlagBadge(node, code) {
    if (node) node.innerHTML = flagSvg(code);
  }

  function setHeroTime(country) {
    el.heroClock.textContent = formatLocalTime(country.utcOffsetMinutes);
    el.heroDate.textContent = formatLocalDate(country.utcOffsetMinutes);
    setFlagBadge(el.heroFlag, country.code);
    setFlagBadge(el.selectedFlag, country.code);
  }

  function renderCountryGrid(countries) {
    el.countryGrid.innerHTML = '';
    countries.forEach(country => {
      const stateInfo = marketState(country);
      const btn = document.createElement('button');
      btn.className = 'countryBtn' + (country.code === state.selectedCountry ? ' active' : '');
      btn.dataset.country = country.code;
      btn.innerHTML = `
        <div class="countryTop">
          <div class="countryFlag">${flagSvg(country.code)}</div>
          <div>
            <strong>${country.name}</strong>
            <span>${country.market}</span>
          </div>
        </div>
        <div class="countryMeta">
          <div>Local Time: <b>${stateInfo.localTime}</b></div>
          <div>Status: <b>${stateInfo.badge}</b></div>
          <div>Open: <b>${parseMinuteToText(country.openMinute)}</b></div>
          <div>Close: <b>${parseMinuteToText(country.closeMinute)}</b></div>
        </div>
      `;
      btn.addEventListener('click', () => {
        state.selectedCountry = country.code;
        writePreference('cync_country', country.code);
        refreshDashboard();
        showToast(`${country.name} selected`);
      });
      el.countryGrid.appendChild(btn);
    });
  }

  function updateActiveCountryButton() {
    document.querySelectorAll('.countryBtn').forEach(btn => {
      btn.classList.toggle('active', btn.dataset.country === state.selectedCountry);
    });
  }

  function renderDashboard(data) {
    state.dashboard = data;
    if (!Array.isArray(data.countries) || !data.countries.length) return;
    const selected = data.countries.find(c => c.code === state.selectedCountry) || data.countries[0];
    state.selectedCountry = selected.code;
    const market = marketState(selected);

    el.selectedCountryMeta.textContent = `${selected.market} • ${selected.timezoneLabel}`;
    el.selectedBadge.textContent = market.badge;
    setFlagBadge(el.selectedFlag, selected.code);
    setFlagBadge(el.heroFlag, selected.code);
    el.selectedName.textContent = selected.name;
    el.selectedTime.textContent = market.localTime;
    el.selectedMarket.textContent = selected.market;
    el.selectedTz.textContent = selected.timezoneLabel;
    el.selectedUsd.textContent = selected.usdRate;
    el.selectedGold.textContent = selected.gold24 + " / " + selected.gold22;
    updateConversion();
    el.selectedOpen.textContent = parseMinuteToText(selected.openMinute);
    el.selectedClose.textContent = parseMinuteToText(selected.closeMinute);
    el.selectedState.textContent = market.badge;
    el.selectedCountdown.textContent = market.countdown;
    el.selectedNote.textContent = selected.note;

    el.usdSummary.textContent = selected.usdRate;
    el.goldSummary.textContent = selected.gold24;
    el.currencyMeta.textContent = `${selected.name} • FX snapshot 09 Dec 2026`;
    el.goldMeta.textContent = `24K estimate | 22K: ${selected.gold22}`;
    el.marketState.textContent = market.badge;
    el.marketCountdown.textContent = `${market.badge === 'OPEN' ? 'Closes in' : 'Opens in'} ${market.countdown}`;
    el.portalState.textContent = 'Portal Live';
    el.portalText.textContent = 'Live';
    el.portalLed.style.background = 'var(--green)';
    el.footerState.textContent = market.badge === 'OPEN' ? 'Market Active' : 'Market Closed';
    el.footerVersion.textContent = `Firmware ${data.firmwareVersion || '3.0.1'}`;

    renderCountryGrid(data.countries);
    updateActiveCountryButton();

    el.topClients.textContent = state.status ? state.status.clients : '0';
    el.topHeap.textContent = state.status ? `${Math.round(state.status.free_heap / 1024)} KB` : '--';
    el.clientsSummary.textContent = state.status ? String(state.status.clients) : '--';
    el.heapSummary.textContent = state.status ? `${Math.round(state.status.free_heap / 1024)} KB` : '--';

    setHeroTime(selected);
    updateGauge(state.status);
  }

  function updateGauge(status) {
    if (!status) return;
    if (!status) return;
    el.cpuValue.textContent = String(status.cpu_mhz || 80);
    el.cpuGauge.style.strokeDashoffset = String(301.6 - (Math.min(status.cpu_mhz || 80, 160) / 160) * 301.6);
    el.heapValue.textContent = `${Math.round((status.free_heap || 0) / 1024)} KB`;
    el.flashValue.textContent = `${status.flash_mb || 4} MB`;
    el.sketchValue.textContent = `${status.sketch_kb || 0} KB`;
    el.freeSketchValue.textContent = `${status.free_sketch_kb || 0} KB`;
    el.chipValue.textContent = status.chip || '--';
    el.resetValue.textContent = status.reset_reason || '--';
    el.uptimeValue.textContent = status.uptime || '--';
    el.heapBar.style.width = `${Math.min(100, Math.max(10, (status.free_heap || 40000) / 1200))}%`;
    el.heapBadge.textContent = (status.free_heap || 0) > 30000 ? 'Healthy' : 'Low';
  }

  function updateBrowserInfo() {
    const ua = navigator.userAgent;
    let browser = 'Browser';
    if (ua.includes('Edg/')) browser = 'Edge';
    else if (ua.includes('Chrome/') && !ua.includes('Edg/')) browser = 'Chrome';
    else if (ua.includes('Firefox/')) browser = 'Firefox';
    else if (ua.includes('Safari/') && !ua.includes('Chrome/')) browser = 'Safari';

    const os = /Android/.test(ua) ? 'Android' :
               /iPhone|iPad|iPod/.test(ua) ? 'iOS' :
               /Windows/.test(ua) ? 'Windows' :
               /Mac OS X/.test(ua) ? 'macOS' :
               /Linux/.test(ua) ? 'Linux' : 'Unknown';

    const mode = window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches ? 'Dark' : 'Light';
    el.browserValue.textContent = `${browser} / ${os}`;
    el.langValue.textContent = navigator.language || '--';
    el.resolutionValue.textContent = `${window.innerWidth} × ${window.innerHeight}`;
    el.colorModeValue.textContent = mode;
  }

  async function safeFetchJson(url) {
    try {
      const r = await fetch(url, { cache: 'no-store' });
      if (!r.ok) return null;
      return await r.json();
    } catch (err) {
      console.log(err);
      return null;
    }
  }

  async function refreshStatus() {
    const [status, wifi] = await Promise.all([
      safeFetchJson('/api/status'),
      safeFetchJson('/api/wifi')
    ]);

    if (status) state.status = status;
    if (wifi) state.wifi = wifi;

    const s = state.status;
    const w = state.wifi;

    if (!s && !w) {
      el.portalText.textContent = 'Refresh Paused';
      el.portalState.textContent = 'Offline';
      el.portalLed.style.background = 'var(--red)';
      el.footerState.textContent = 'Waiting for API';
      return;
    }

    if (w) {
      el.wifiSsid.textContent = w.ssid || 'CYNCNLEAP';
      el.wifiIp.textContent = w.ip || '192.168.4.1';
      el.wifiChannel.textContent = String(w.channel ?? 6);
      el.wifiClients.textContent = String(w.clients ?? 0);
      el.wifiSecurity.textContent = w.security || '--';
      el.wifiGateway.textContent = w.gateway || '192.168.4.1';
      el.wifiSubnet.textContent = w.subnet || '255.255.255.0';
      el.wifiPower.textContent = `${w.power_dbm || '20.5'} dBm`;
    }

    if (s) {
      el.topClients.textContent = String(s.clients ?? 0);
      el.topHeap.textContent = `${Math.round((s.free_heap || 0) / 1024)} KB`;
      el.clientsSummary.textContent = String(s.clients ?? 0);
      el.heapSummary.textContent = `${Math.round((s.free_heap || 0) / 1024)} KB`;
      updateGauge(s);
      el.portalText.textContent = (s.clients || 0) > 0 ? 'Visitor Connected' : 'Live';
      el.portalState.textContent = (s.clients || 0) > 0 ? 'Visitor Connected' : 'Portal Live';
      el.portalLed.style.background = 'var(--green)';
      el.footerState.textContent = (s.clients || 0) > 0 ? 'Client Connected' : 'Ready';
    }
  }

  async function refreshDashboard() {
    const data = await safeFetchJson(`/api/dashboard?country=${encodeURIComponent(state.selectedCountry)}`);
    if (data) {
      renderDashboard(data);
    }
  }

  let refreshInProgress = false;
  async function refreshAll() {
    if (refreshInProgress) return;
    refreshInProgress = true;
    try { await refreshStatus(); await refreshDashboard(); }
    finally { refreshInProgress = false; }
  }

  function bootAnimation() {
    let progress = 0;
    const timer = setInterval(() => {
      progress += 2;
      el.loadFill.style.width = `${progress}%`;
      if (progress < 25) el.loadText.textContent = 'Initializing hotspot...';
      else if (progress < 50) el.loadText.textContent = 'Loading dashboard engine...';
      else if (progress < 75) el.loadText.textContent = 'Preparing country intelligence...';
      else if (progress < 100) el.loadText.textContent = 'Opening premium portal...';
      else el.loadText.textContent = 'Ready';
      if (progress >= 100) {
        clearInterval(timer);
        setTimeout(() => {
          el.loading.style.opacity = '0';
          setTimeout(() => el.loading.remove(), 380);
        }, 240);
      }
    }, 24);
  }

  function createParticles() {
    const container = byId('particles');
    for (let i = 0; i < 24; i++) {
      const s = document.createElement('span');
      s.className = 'particle';
      s.style.left = `${Math.random() * 100}%`;
      s.style.width = s.style.height = `${3 + Math.random() * 6}px`;
      s.style.animationDuration = `${8 + Math.random() * 10}s`;
      s.style.animationDelay = `${Math.random() * 8}s`;
      s.style.opacity = `${0.08 + Math.random() * 0.22}`;
      container.appendChild(s);
    }
  }

  function bindNav() {
    el.navButtons.forEach(btn => {
      btn.addEventListener('click', () => {
        el.navButtons.forEach(x => x.classList.remove('active'));
        btn.classList.add('active');
        const target = byId(btn.dataset.target);
        if (target) target.scrollIntoView({ behavior: 'smooth', block: 'start' });
      });
    });
  }

  function bindTheme() {
    el.themeSelect.addEventListener('change', () => applyTheme(el.themeSelect.value));
  }

  function tickClock() {
    const selected = (state.dashboard && state.dashboard.countries)
      ? state.dashboard.countries.find(c => c.code === state.selectedCountry) || state.dashboard.countries[0]
      : null;
    if (!selected) return;

    const time = formatLocalTime(selected.utcOffsetMinutes);
    const date = formatLocalDate(selected.utcOffsetMinutes);
    el.heroClock.textContent = time;
    el.heroDate.textContent = date;
    el.heroFlag.textContent = selected.flag;

    // update country card times live
    document.querySelectorAll('.countryBtn').forEach(btn => {
      const code = btn.dataset.country;
      const c = state.dashboard.countries.find(x => x.code === code);
      if (!c) return;
      const mk = marketState(c);
      btn.querySelector('.countryMeta').innerHTML = `
        <div>Local Time: <b>${mk.localTime}</b></div>
        <div>Status: <b>${mk.badge}</b></div>
        <div>Open: <b>${parseMinuteToText(c.openMinute)}</b></div>
        <div>Close: <b>${parseMinuteToText(c.closeMinute)}</b></div>
      `;
    });

    const mk = marketState(selected);
    el.selectedTime.textContent = mk.localTime;
    el.marketState.textContent = mk.badge;
    el.marketCountdown.textContent = `${mk.badge === 'OPEN' ? 'Closes in' : 'Opens in'} ${mk.countdown}`;
    el.selectedState.textContent = mk.badge;
    el.selectedCountdown.textContent = mk.countdown;
    el.selectedBadge.textContent = mk.badge;
  }

  function updateConversion() {
    if (!state.dashboard) return;
    const c = state.dashboard.countries.find(x => x.code === state.selectedCountry) || state.dashboard.countries[0];
    const raw = byId('usdAmount').value;
    const amount = Number(raw);
    const match = c.usdRate.match(/[0-9.]+$/);
    if (!match) { byId('conversionResult').textContent = 'Rate unavailable'; return; }
    const rate = Number(match[0]);
    const unit = {IN:'INR',US:'USD',UK:'GBP',DE:'EUR',JP:'JPY',AE:'AED',SG:'SGD',AU:'AUD',CA:'CAD',FR:'EUR'}[c.code];
    byId('conversionResult').textContent = raw !== '' && Number.isFinite(amount) && amount >= 0 && amount <= 1e9 ? (amount * rate).toLocaleString(undefined,{style:'currency',currency:unit}) : 'Enter a valid amount';
  }
  function init() {
    byId('usdAmount').addEventListener('input', updateConversion);
    cache();
    createParticles();
    bindNav();
    bindTheme();
    applyTheme(state.theme, false);
    bootAnimation();
    updateBrowserInfo();
    refreshAll();
    state.pollTimer = setInterval(refreshAll, 6000);
    setInterval(updateBrowserInfo, 5000);
    setInterval(tickClock, 1000);
  }

  init();
})();
</script>
</body>
</html>
)rawliteral";

const char ADMIN_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en" data-theme="dark">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>CYNCNLEAP | Diagnostics</title>
  <style>
    body{
      margin:0;
      font-family:Arial,Helvetica,sans-serif;
      background:#08111f;
      color:#eef4ff;
      padding:24px;
    }
    .box{
      max-width:900px;
      margin:0 auto;
      background:rgba(255,255,255,.05);
      border:1px solid rgba(255,255,255,.09);
      border-radius:22px;
      padding:22px;
      backdrop-filter:blur(12px);
    }
    h1{ margin-top:0; font-weight:300; letter-spacing:.12em; }
    .row{
      display:flex;
      justify-content:space-between;
      gap:12px;
      padding:12px 0;
      border-bottom:1px solid rgba(255,255,255,.08);
    }
    .row:last-child{ border-bottom:none; }
    button, a.btn{
      display:inline-block;
      margin-top:16px;
      background:#4ea1ff;
      color:#fff;
      text-decoration:none;
      border:none;
      padding:12px 16px;
      border-radius:14px;
      font-weight:700;
      cursor:pointer;
    }
    a.btn.secondary{ background:rgba(255,255,255,.09); margin-left:10px; }
    .grid{ display:grid; grid-template-columns:repeat(2, minmax(0,1fr)); gap:14px; margin-top:18px; }
    .card{
      background:rgba(255,255,255,.04);
      border:1px solid rgba(255,255,255,.08);
      border-radius:18px;
      padding:16px;
    }
    .muted{ color:#91a4c2; }
    @media (max-width:720px){ .grid{ grid-template-columns:1fr; } }
  </style>
</head>
<body>
  <div class="box">
    <h1>CYNCNLEAP Diagnostics</h1>
    <div class="row"><div>SSID</div><div id="ssid">-</div></div>
    <div class="row"><div>IP</div><div id="ip">-</div></div>
    <div class="row"><div>Clients</div><div id="clients">-</div></div>
    <div class="row"><div>Heap</div><div id="heap">-</div></div>
    <div class="row"><div>Uptime</div><div id="uptime">-</div></div>
    <div class="row"><div>Chip</div><div id="chip">-</div></div>

    <div class="grid">
      <div class="card">
        <strong>System</strong>
        <p class="muted">Firmware diagnostics and hotspot details are shown live.</p>
      </div>
      <div class="card">
        <strong>Safety</strong>
        <p class="muted">Restart only for demos and testing.</p>
      </div>
    </div>

    <p>Restart using the physical reset button.</p>
    <a class="btn secondary" href="/">Back to Dashboard</a>
    <p style="color:#91a4c2;margin-top:18px;">Read-only diagnostics available to connected visitors.</p>
  </div>

<script>
async function load(){
  try{
    const r = await fetch('/api/status', {cache:'no-store'});
    const j = await r.json();
    document.getElementById('ssid').textContent = j.ssid || '-';
    document.getElementById('ip').textContent = j.ip || '-';
    document.getElementById('clients').textContent = j.clients ?? '-';
    document.getElementById('heap').textContent = (j.free_heap ?? '-') + ' B';
    document.getElementById('uptime').textContent = j.uptime || '-';
    document.getElementById('chip').textContent = j.chip || '-';
  }catch(e){}
}
load();
setInterval(load, 1500);
</script>
</body>
</html>
)rawliteral";

const char CSS_PAGE[] PROGMEM = R"rawliteral(
/* CSS is embedded in INDEX_HTML for this single-file build. */
)rawliteral";

const char JS_PAGE[] PROGMEM = R"rawliteral(
/* JavaScript is embedded in INDEX_HTML for this single-file build. */
)rawliteral";

// -----------------------------------------------------------------------------
// HTTP handlers
// -----------------------------------------------------------------------------

void handleRoot() {
  sendNoCacheHeaders();
  server.send_P(200, PSTR("text/html; charset=utf-8"), INDEX_HTML);
}

void handleAdmin() {
  sendNoCacheHeaders();
  server.send_P(200, PSTR("text/html; charset=utf-8"), ADMIN_HTML);
}

void handleCss() {
  server.send_P(200, PSTR("text/css; charset=utf-8"), CSS_PAGE);
}

void handleJs() {
  server.send_P(200, PSTR("application/javascript; charset=utf-8"), JS_PAGE);
}

void handleStatus() {
  sendJsonResponse(buildStatusJson());
}

void handleWifi() {
  sendJsonResponse(buildWifiJson());
}

void handleDashboard() {
  String selectedCode = server.hasArg(F("country")) ? server.arg(F("country")) : String(F("IN"));
  selectedCode.toUpperCase();
  sendJsonResponse(buildDashboardJson(selectedCode));
}


void handleCaptive() {
  captiveRedirect();
}

void handleNotFound() {
  if (server.uri() == "/favicon.ico") {
    server.send(204, "text/plain", "");
    return;
  }
  captiveRedirect();
}

// -----------------------------------------------------------------------------
// Setup / Loop
// -----------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(300);

  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  WiFi.setOutputPower(AP_OUTPUT_POWER_DBM);
  if (!WiFi.softAPConfig(AP_IP, AP_GATEWAY, AP_SUBNET) ||
      !WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, false, AP_MAX_CLIENTS)) {
    Serial.println(F("AP configuration failed; portal disabled."));
    WiFi.mode(WIFI_OFF);
    return;
  }

  dnsServer.start(DNS_PORT, "*", AP_IP);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/index.html", HTTP_GET, handleRoot);
  server.on("/app.css", HTTP_GET, handleCss);
  server.on("/style.css", HTTP_GET, handleCss);
  server.on("/app.js", HTTP_GET, handleJs);
  server.on("/script.js", HTTP_GET, handleJs);

  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/wifi", HTTP_GET, handleWifi);
  server.on("/api/dashboard", HTTP_GET, handleDashboard);

  server.on("/admin", HTTP_GET, handleAdmin);
  // Remote restart disabled for public exhibition reliability.

  server.on("/generate_204", HTTP_ANY, handleCaptive);
  server.on("/fwlink", HTTP_ANY, handleCaptive);
  server.on("/hotspot-detect.html", HTTP_ANY, handleCaptive);
  server.on("/connecttest.txt", HTTP_ANY, handleCaptive);
  server.on("/ncsi.txt", HTTP_ANY, handleCaptive);
  server.on("/redirect", HTTP_ANY, handleCaptive);
  server.on("/canonical.html", HTTP_ANY, handleCaptive);
  server.on("/kindle-wifi/wifistub.html", HTTP_ANY, handleCaptive);
  server.on("/favicon.ico", HTTP_ANY, []() {
    server.send(204, "image/x-icon", "");
  });

  server.onNotFound(handleNotFound);
  server.begin();
  portalReady = true;

  Serial.println();
  Serial.println(F("CYNCNLEAP Smart Information Hub started"));
  Serial.print(F("Hotspot IP: "));
  Serial.println(WiFi.softAPIP());
  Serial.print(F("SSID: "));
  Serial.println(AP_SSID);
  Serial.print(F("Clients allowed: "));
  Serial.println(AP_MAX_CLIENTS);
}

void loop() {
  if (portalReady) {
    dnsServer.processNextRequest();
    server.handleClient();
  }
  yield();
}
