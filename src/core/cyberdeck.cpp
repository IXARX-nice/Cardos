#include "core/cyberdeck.h"
#include "config.h"
#include "core/logic3.h"
#include "core/storage.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include "core/extras.h"
#include "core/ui.h"
#include "core/i18n.h"
#include <SD.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_wifi.h>
#include <mbedtls/sha256.h>
#include <stdio.h>
#include <string.h>

// =============================================================================
// 1. PassivePcap — Capture 802.11 STRICTEMENT PASSIVE vers SD:/cardos/pcap/
//    (zero injection, zero deauth — ring buffer RAM -> flush dans tick())
// =============================================================================
namespace PassivePcap {
  struct RawSlot {
    uint16_t len;
    uint16_t origLen;
    int8_t rssi;
    uint8_t ch;
    uint32_t tsMs;
    uint8_t data[256];
  };
  static constexpr int RING_N = 8;
  static RawSlot s_ring[RING_N];
  static volatile int s_head = 0;
  static volatile int s_tail = 0;
  static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

  static bool s_running = false;
  static bool s_hop = true;
  static uint8_t s_ch = 1;
  static uint32_t s_lastHopMs = 0;
  static uint32_t s_pkts = 0;
  static uint32_t s_bytes = 0;
  static uint32_t s_fileIdx = 0;
  static uint32_t s_curFileBytes = 0;
  static String s_curFile;
  static File s_fp;
  static std::vector<PcapSsidStat> s_ssids;

  static void recordSsid(const uint8_t* f, int len, int8_t rssi) {
    // Beacon (0x80) ou Probe Resp (0x50), IE SSID a partir de l'offset 36
    if (len < 38) return;
    if (f[0] != 0x80 && f[0] != 0x50) return;
    int off = 36;
    if (f[off] != 0) return; // Tag 0 = SSID
    int slen = f[off + 1];
    if (slen <= 0 || slen > 32 || off + 2 + slen > len) return;
    char name[33];
    for (int i = 0; i < slen; i++) {
      uint8_t c = f[off + 2 + i];
      name[i] = (c >= 32 && c < 127) ? (char)c : '?';
    }
    name[slen] = '\0';
    for (auto& st : s_ssids) {
      if (strcmp(st.ssid, name) == 0) {
        st.seen++;
        st.rssi = rssi;
        return;
      }
    }
    if (s_ssids.size() < 16) {
      PcapSsidStat st;
      strncpy(st.ssid, name, 32);
      st.ssid[32] = '\0';
      st.rssi = rssi;
      st.seen = 1;
      s_ssids.push_back(st);
    }
  }

  static void IRAM_ATTR promiscCb(void* buf, wifi_promiscuous_pkt_type_t type) {
    if (!s_running || type != WIFI_PKT_MGMT) return;
    const wifi_promiscuous_pkt_t* pkt = (const wifi_promiscuous_pkt_t*)buf;
    int len = pkt->rx_ctrl.sig_len;
    if (len <= 0) return;
    int cap = (len > 256) ? 256 : len;

    portENTER_CRITICAL_ISR(&s_mux);
    int next = (s_head + 1) % RING_N;
    if (next != s_tail) {
      RawSlot& sl = s_ring[s_head];
      sl.len = (uint16_t)cap;
      sl.origLen = (uint16_t)len;
      sl.rssi = pkt->rx_ctrl.rssi;
      sl.ch = pkt->rx_ctrl.channel;
      sl.tsMs = millis();
      memcpy(sl.data, pkt->payload, (size_t)cap);
      s_head = next;
    }
    portEXIT_CRITICAL_ISR(&s_mux);
  }

  static bool rotateFile() {
    if (s_fp) { s_fp.flush(); s_fp.close(); }
    if (!STO.sdOk) return false;
    SD.mkdir(DIR_ROOT);
    SD.mkdir(DIR_PCAP);
    s_fileIdx++;
    char path[48];
    snprintf(path, sizeof(path), "%s/cap-%03lu.pcap", DIR_PCAP, (unsigned long)s_fileIdx);
    s_fp = SD.open(path, FILE_WRITE);
    if (!s_fp) return false;
    uint8_t gh[24];
    CardLogic3::pcapGlobalHeader(gh, 256, 105); // IEEE 802.11
    s_fp.write(gh, 24);
    s_fp.flush();
    s_curFile = path;
    s_curFileBytes = 24;
    s_bytes += 24;
    return true;
  }

  bool start(bool hopChannels) {
    if (s_running) return true;
    if (!STO.sdOk) return false;
    s_hop = hopChannels;
    s_ssids.clear();
    s_pkts = 0;
    s_bytes = 0;
    s_head = s_tail = 0;
    s_ch = 1;
    s_lastHopMs = millis();
    if (!rotateFile()) return false;

    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false);
    wifi_promiscuous_filter_t filt;
    filt.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
    esp_wifi_set_promiscuous_filter(&filt);
    esp_wifi_set_promiscuous_rx_cb(&promiscCb);
    esp_wifi_set_channel(s_ch, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(true);
    s_running = true;
    return true;
  }

  void stop() {
    if (!s_running) return;
    s_running = false;
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    if (s_fp) { s_fp.flush(); s_fp.close(); }
  }

  void tick() {
    if (!s_running) return;
    if (s_hop && millis() - s_lastHopMs >= 450) {
      s_lastHopMs = millis();
      s_ch = (s_ch % 13) + 1;
      esp_wifi_set_channel(s_ch, WIFI_SECOND_CHAN_NONE);
    }
    int flushed = 0;
    while (flushed < 4) {
      RawSlot local;
      bool has = false;
      portENTER_CRITICAL(&s_mux);
      if (s_tail != s_head) {
        local = s_ring[s_tail];
        s_tail = (s_tail + 1) % RING_N;
        has = true;
      }
      portEXIT_CRITICAL(&s_mux);
      if (!has) break;

      recordSsid(local.data, local.len, local.rssi);
      if (s_curFileBytes + 16 + local.len > 262144u) rotateFile();
      if (s_fp) {
        uint8_t ph[16];
        CardLogic3::pcapPacketHeader(ph, local.tsMs / 1000u, (local.tsMs % 1000u) * 1000u,
                                     local.len, local.origLen);
        s_fp.write(ph, 16);
        s_fp.write(local.data, local.len);
        s_curFileBytes += 16 + local.len;
        s_bytes += 16 + local.len;
        s_pkts++;
      }
      flushed++;
    }
    if (flushed > 0 && s_fp && (s_pkts % 16 == 0)) s_fp.flush();
  }

  bool running() { return s_running; }
  bool hopEnabled() { return s_hop; }
  void setHop(bool on) { s_hop = on; }
  uint8_t currentChannel() { return s_ch; }
  uint32_t packetCount() { return s_pkts; }
  uint32_t bytesWritten() { return s_bytes; }
  uint32_t fileIndex() { return s_fileIdx; }
  String currentFile() { return s_curFile; }
  std::vector<PcapSsidStat> topSsids() { return s_ssids; }
} // namespace PassivePcap

// =============================================================================
// 2. DnsSinkhole — Repondeur DNS UDP:53 local defensif (liste noire sur SD)
// =============================================================================
namespace DnsSinkhole {
  static WiFiUDP s_udp;
  static bool s_running = false;
  static uint32_t s_blocked = 0;
  static uint32_t s_allowed = 0;
  static String s_lastDom;
  static std::vector<String> s_rules;

  void reloadRules() {
    s_rules.clear();
    if (!STO.sdOk) return;
    if (!SD.exists(FILE_DNSBLOCK)) {
      File wf = SD.open(FILE_DNSBLOCK, FILE_WRITE);
      if (wf) {
        wf.println("doubleclick.net");
        wf.println("googlesyndication.com");
        wf.println("telemetry.local");
        wf.println("ads.example.com");
        wf.close();
      }
    }
    File f = SD.open(FILE_DNSBLOCK, FILE_READ);
    if (!f) return;
    while (f.available() && s_rules.size() < 64) {
      String line = f.readStringUntil('\n');
      line.trim();
      if (line.length() > 0 && !line.startsWith("#")) s_rules.push_back(line);
    }
    f.close();
  }

  bool start() {
    if (s_running) return true;
    if (!WIFI_MGR.isConnected() && WiFi.getMode() != WIFI_AP && WiFi.getMode() != WIFI_AP_STA) {
      return false;
    }
    reloadRules();
    if (!s_udp.begin(53)) return false;
    s_blocked = s_allowed = 0;
    s_running = true;
    return true;
  }

  void stop() {
    if (!s_running) return;
    s_udp.stop();
    s_running = false;
  }

  void tick() {
    if (!s_running) return;
    int pktSize = s_udp.parsePacket();
    if (pktSize < 12) return;
    uint8_t buf[300];
    int len = s_udp.read(buf, sizeof(buf));
    if (len < 12) return;
    char dom[96];
    size_t qEnd = CardLogic3::parseDnsName(buf, (size_t)len, 12, dom, sizeof(dom));
    if (qEnd == 0 || qEnd + 4 > (size_t)len) return;
    s_lastDom = dom;
    bool hit = false;
    for (const auto& r : s_rules) {
      if (CardLogic3::domainMatchesRule(dom, r.c_str())) { hit = true; break; }
    }
    if (hit) {
      s_blocked++;
      // Reponse A = 0.0.0.0
      buf[2] = 0x81; buf[3] = 0x80; // QR=1, RD=1, RA=1
      buf[6] = 0x00; buf[7] = 0x01; // ANCOUNT=1
      size_t respLen = qEnd + 4;
      if (respLen + 16 <= sizeof(buf)) {
        uint8_t ans[16] = {
          0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01,
          0x00, 0x00, 0x00, 0x3C, // TTL 60s
          0x00, 0x04, 0x00, 0x00, 0x00, 0x00
        };
        memcpy(buf + respLen, ans, 16);
        respLen += 16;
        s_udp.beginPacket(s_udp.remoteIP(), s_udp.remotePort());
        s_udp.write(buf, respLen);
        s_udp.endPacket();
      }
    } else {
      s_allowed++;
      // REFUSED (permet au client de fallback sur son DNS secondaire)
      buf[2] = 0x81; buf[3] = 0x85;
      buf[6] = 0x00; buf[7] = 0x00;
      s_udp.beginPacket(s_udp.remoteIP(), s_udp.remotePort());
      s_udp.write(buf, (size_t)len);
      s_udp.endPacket();
    }
  }

  bool running() { return s_running; }
  uint32_t blockedCount() { return s_blocked; }
  uint32_t allowedCount() { return s_allowed; }
  size_t ruleCount() { return s_rules.size(); }
  String lastDomain() { return s_lastDom; }
} // namespace DnsSinkhole

// =============================================================================
// 3. ThermalMgr — Capteur interne ESP32-S3 + auto-throttle 80 MHz
// =============================================================================
namespace ThermalMgr {
  static bool s_auto = true;
  static bool s_throttled = false;
  static float s_temp = 38.0f;
  static uint32_t s_lastReadMs = 0;

  void setAutoThrottle(bool on) { s_auto = on; }
  bool autoThrottle() { return s_auto; }
  bool throttled() { return s_throttled; }
  float dieTempC() { return s_temp; }

  int estimatedMw() {
    int mhz = (int)getCpuFrequencyMhz();
    return CardLogic3::estimatePowerMw(mhz, SYS.s.brightness, WIFI_MGR.isEnabled(),
                                       SYS.s.btOn, !SYS.s.silent && !SYS.s.dnd);
  }

  void tick() {
    if (millis() - s_lastReadMs < 2000) return;
    s_lastReadMs = millis();
    float t = temperatureRead();
    if (t > -20.0f && t < 120.0f) s_temp = t;
    if (s_auto && s_temp >= 72.0f && !s_throttled) {
      s_throttled = true;
      setCpuFrequencyMhz(80);
      toast(L3("Chauffe! CPU -> 80MHz", "Thermal! CPU -> 80MHz", "Calore! CPU -> 80MHz"), 2500);
    } else if (s_throttled && s_temp <= 62.0f) {
      s_throttled = false;
      SYS.applyPowerProfile();
    }
  }
} // namespace ThermalMgr

// =============================================================================
// 4. LoadoutMgr — Bundles Cyberdeck (themes + reglages + favoris)
// =============================================================================
namespace LoadoutMgr {
  static int jInt(const String& j, const char* key, int defVal) {
    String pat = String("\"") + key + "\":";
    int k = j.indexOf(pat);
    if (k < 0) return defVal;
    int p = k + pat.length();
    while (p < (int)j.length() && (j[p] == ' ' || j[p] == '\t')) p++;
    return j.substring(p).toInt();
  }

  static String jStr(const String& j, const char* key) {
    String pat = String("\"") + key + "\":";
    int k = j.indexOf(pat);
    if (k < 0) return "";
    int q1 = j.indexOf('"', k + pat.length());
    if (q1 < 0) return "";
    int q2 = j.indexOf('"', q1 + 1);
    if (q2 < 0) return "";
    return j.substring(q1 + 1, q2);
  }

  std::vector<String> list() {
    std::vector<String> out;
    if (!STO.sdOk) return out;
    SD.mkdir(DIR_LOADOUTS);
    auto items = STO.list(&SD, DIR_LOADOUTS);
    for (auto& e : items) {
      if (!e.isDir && STO.hasExt(e.name, ".json")) out.push_back(e.name);
    }
    return out;
  }

  bool exportLoadout(const String& name, String& outErr) {
    if (!STO.sdOk) { outErr = L3("SD absente", "SD missing", "SD assente"); return false; }
    SD.mkdir(DIR_LOADOUTS);
    String fn = name;
    if (!fn.endsWith(".json")) fn += ".json";
    String path = String(DIR_LOADOUTS) + "/" + fn;
    String favs[FavMgr::MAX_FAVS];
    FavMgr::load(favs);
    String j = "{\n";
    j += "  \"name\": \"" + name + "\",\n";
    j += "  \"theme\": " + String((int)SYS.s.theme) + ",\n";
    j += "  \"m3style\": " + String((int)SYS.s.m3Style) + ",\n";
    j += "  \"bright\": " + String((int)SYS.s.brightness) + ",\n";
    j += "  \"dim\": " + String((int)SYS.s.dimTimeoutSec) + ",\n";
    j += "  \"dnd\": " + String(SYS.s.dnd ? 1 : 0) + ",\n";
    j += "  \"pwr\": " + String((int)SYS.s.powerProfile) + ",\n";
    j += "  \"lang\": " + String((int)SYS.s.lang) + ",\n";
    j += "  \"tz\": " + String((int)SYS.s.tzIndex) + ",\n";
    j += "  \"wall\": \"" + SYS.s.wallpaperPath + "\",\n";
    j += "  \"fav0\": \"" + favs[0] + "\",\n";
    j += "  \"fav1\": \"" + favs[1] + "\",\n";
    j += "  \"fav2\": \"" + favs[2] + "\",\n";
    j += "  \"fav3\": \"" + favs[3] + "\"\n";
    j += "}\n";
    if (!STO.writeFile(&SD, path, j)) {
      outErr = L3("Ecriture KO", "Write error", "Errore scrittura");
      return false;
    }
    return true;
  }

  bool importLoadout(const String& name, String& outErr) {
    if (!STO.sdOk) { outErr = L3("SD absente", "SD missing", "SD assente"); return false; }
    String path = String(DIR_LOADOUTS) + "/" + name;
    String j;
    j = STO.readFile(&SD, path, 4096);
    if (!j.length()) {
      outErr = L3("Lecture KO", "Read error", "Errore lettura");
      return false;
    }
    SYS.s.theme = (uint8_t)jInt(j, "theme", SYS.s.theme);
    SYS.s.m3Style = (uint8_t)jInt(j, "m3style", SYS.s.m3Style);
    SYS.s.brightness = (uint8_t)jInt(j, "bright", SYS.s.brightness);
    SYS.s.dimTimeoutSec = (uint8_t)jInt(j, "dim", SYS.s.dimTimeoutSec);
    SYS.s.dnd = jInt(j, "dnd", 0) != 0;
    SYS.s.powerProfile = (uint8_t)jInt(j, "pwr", 2);
    SYS.s.tzIndex = (uint8_t)jInt(j, "tz", 1);
    SYS.setLang((Lang)(jInt(j, "lang", SYS.s.lang) % (int)Lang::COUNT), false);
    String wall = jStr(j, "wall");
    if (wall.length()) SYS.s.wallpaperPath = wall;
    String favs[FavMgr::MAX_FAVS];
    favs[0] = jStr(j, "fav0");
    favs[1] = jStr(j, "fav1");
    favs[2] = jStr(j, "fav2");
    favs[3] = jStr(j, "fav3");
    FavMgr::save(favs);
    SYS.applyPowerProfile();
    SYS.applyTimezone();
    SYS.applyBrightness();
    SYS.rebuildTheme();
    SYS.save();
    return true;
  }
} // namespace LoadoutMgr

// =============================================================================
// 5. OtaVerify — Hash SHA-256 des images .bin dans /cardos/ota/
// =============================================================================
namespace OtaVerify {
  String computeSdSha256(const char* path, uint32_t* outSize) {
    if (outSize) *outSize = 0;
    if (!STO.sdOk || !path) return "";
    File f = SD.open(path, FILE_READ);
    if (!f) return "";
    uint32_t sz = (uint32_t)f.size();
    if (outSize) *outSize = sz;
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts_ret(&ctx, 0);
    uint8_t buf[1024];
    while (f.available()) {
      int rd = f.read(buf, sizeof(buf));
      if (rd <= 0) break;
      mbedtls_sha256_update_ret(&ctx, buf, (size_t)rd);
    }
    f.close();
    uint8_t hash[32];
    mbedtls_sha256_finish_ret(&ctx, hash);
    mbedtls_sha256_free(&ctx);
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", hash[i]);
    hex[64] = '\0';
    return String(hex);
  }
} // namespace OtaVerify

// =============================================================================
// 6. BgTasks — Ordonnanceur cooperatif des services de fond
// =============================================================================
namespace BgTasks {
  int activeCount() {
    int n = 0;
    if (PassivePcap::running()) n++;
    if (DnsSinkhole::running()) n++;
    if (ThermalMgr::throttled()) n++;
    return n;
  }
  void tickAll() {
    PassivePcap::tick();
    DnsSinkhole::tick();
    ThermalMgr::tick();
  }
} // namespace BgTasks
