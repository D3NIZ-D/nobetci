#include "radio_wifi.h"

#include <WiFi.h>
#include <esp_wifi.h>

#include "text.h"

namespace radio {

static QueueHandle_t queue = nullptr;
static volatile Watch mode = Watch::Deauth;
static core::Mac target;
static bool on = false;

static portMUX_TYPE camMux = portMUX_INITIALIZER_UNLOCKED;
static core::CamHunter hunter;
static uint32_t targetBytes = 0;

// Runs in the Wi-Fi task: keep it short, never touch the display or SD card, never block on a full queue.
static void onPacket(void* buf, wifi_promiscuous_pkt_type_t) {
  const auto* p = static_cast<const wifi_promiscuous_pkt_t*>(buf);
  Event e;
  if (!core::parseFrame(p->payload, p->rx_ctrl.sig_len, e.frame)) return;
  switch (mode) {
    case Watch::Deauth:
      if (!e.frame.isDeauth()) return;
      break;
    case Watch::Cameras: {
      char ssid[33] = "";
      const char* raw;
      if (e.frame.type == core::FrameType::Mgmt && (e.frame.subtype == core::SUB_BEACON || e.frame.subtype == core::SUB_PROBE_RESP) &&
          p->rx_ctrl.sig_len > 4) {
        if (const size_t n = core::frameSsid(p->payload, p->rx_ctrl.sig_len - 4, raw)) core::sanitize(raw, n, ssid, sizeof ssid);
      }
      const uint32_t now = millis();
      portENTER_CRITICAL(&camMux);
      hunter.add(now, e.frame, p->rx_ctrl.sig_len, p->rx_ctrl.rssi, p->rx_ctrl.channel, ssid);
      portEXIT_CRITICAL(&camMux);
      return;
    }
    case Watch::Device:
      if (!(e.frame.src == target)) return;
      if (e.frame.type == core::FrameType::Data) {
        portENTER_CRITICAL(&camMux);
        targetBytes += p->rx_ctrl.sig_len;
        portEXIT_CRITICAL(&camMux);
      }
      break;
  }
  e.rssi = p->rx_ctrl.rssi;
  e.channel = p->rx_ctrl.channel;
  xQueueSend(queue, &e, 0);
}

bool wifiOn() {
  if (on) return true;
  if (!queue) queue = xQueueCreate(64, sizeof(Event));
  WiFi.persistent(false);
  if (!queue || !WiFi.mode(WIFI_STA)) return false;
  WiFi.setAutoReconnect(false);
  // Channels 1-13, as used in Turkey and most of Europe.
  wifi_country_t c = {};
  memcpy(c.cc, "TR", 3);
  c.schan = 1;
  c.nchan = 13;
  c.policy = WIFI_COUNTRY_POLICY_MANUAL;
  esp_wifi_set_country(&c);
  esp_wifi_set_ps(WIFI_PS_NONE);
  on = true;
  return true;
}

void wifiOff() {
  if (!on) return;
  watchStop();
  WiFi.scanDelete();
  WiFi.mode(WIFI_OFF);
  on = false;
}

void watchStart(Watch w, const core::Mac* t) {
  if (!wifiOn()) return;
  esp_wifi_set_promiscuous(false);
  mode = w;
  if (t) target = *t;
  xQueueReset(queue);
  wifi_promiscuous_filter_t f = {};
  f.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
  if (w != Watch::Deauth) f.filter_mask |= WIFI_PROMIS_FILTER_MASK_DATA | WIFI_PROMIS_FILTER_MASK_DATA_MPDU | WIFI_PROMIS_FILTER_MASK_DATA_AMPDU;
  takeBytes();
  esp_wifi_set_promiscuous_filter(&f);
  esp_wifi_set_promiscuous_rx_cb(onPacket);
  esp_wifi_set_promiscuous(true);
}

void watchStop() {
  if (on) esp_wifi_set_promiscuous(false);
}

void setChannel(uint8_t ch) { esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE); }

bool nextEvent(Event& e) { return queue && xQueueReceive(queue, &e, 0) == pdTRUE; }

void camClear() {
  portENTER_CRITICAL(&camMux);
  hunter.clear();
  portEXIT_CRITICAL(&camMux);
}

void camEndVisit(uint32_t now, uint8_t ch, uint32_t dwellMs) {
  portENTER_CRITICAL(&camMux);
  hunter.endVisit(now, ch, dwellMs);
  portEXIT_CRITICAL(&camMux);
}

int camList(core::CamDevice* out, int maxOut) {
  static core::CamHunter copy;  // sorting happens outside the lock
  portENTER_CRITICAL(&camMux);
  copy = hunter;
  portEXIT_CRITICAL(&camMux);
  return core::camSort(copy, out, maxOut);
}

void camLogged(const core::Mac& m, core::CamLevel l) {
  portENTER_CRITICAL(&camMux);
  if (auto* d = hunter.find(m)) d->logged = l;
  portEXIT_CRITICAL(&camMux);
}

void camTested(const core::Mac& m, core::CamTest r) {
  portENTER_CRITICAL(&camMux);
  if (auto* d = hunter.find(m)) d->test = r;
  portEXIT_CRITICAL(&camMux);
}

uint32_t takeBytes() {
  portENTER_CRITICAL(&camMux);
  const uint32_t b = targetBytes;
  targetBytes = 0;
  portEXIT_CRITICAL(&camMux);
  return b;
}

void scanStart() {
  if (!wifiOn()) return;
  watchStop();
  WiFi.scanDelete();
  WiFi.scanNetworks(true /*async*/, true /*hidden*/, true /*passive*/, 220);
}

static core::Security toSecurity(wifi_auth_mode_t m) {
  using S = core::Security;
  switch (m) {
    case WIFI_AUTH_OPEN:
    case WIFI_AUTH_OWE: return S::Open;  // OWE encrypts but has no password or authentication
    case WIFI_AUTH_WEP: return S::Wep;
    case WIFI_AUTH_WPA_PSK: return S::Wpa;
    case WIFI_AUTH_WPA2_PSK:
    case WIFI_AUTH_WPA_WPA2_PSK: return S::Wpa2;
    case WIFI_AUTH_WPA2_WPA3_PSK:
    case WIFI_AUTH_WPA3_PSK: return S::Wpa3;
    case WIFI_AUTH_ENTERPRISE:
    case WIFI_AUTH_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE: return S::Enterprise;
    default: return S::Unknown;
  }
}

int scanResult(core::Ap* out, int maxOut) {
  const int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return -1;
  int w = 0;
  for (int i = 0; i < n && w < maxOut; i++) {
    const auto* r = static_cast<const wifi_ap_record_t*>(WiFi.getScanInfoByIndex(i));
    if (!r) continue;
    core::Ap& a = out[w++];
    core::sanitize(reinterpret_cast<const char*>(r->ssid), 32, a.ssid, sizeof a.ssid);
    memcpy(a.bssid.b, r->bssid, 6);
    a.channel = r->primary;
    a.rssi = r->rssi;
    a.sec = toSecurity(r->authmode);
  }
  WiFi.scanDelete();
  return w;
}

}  // namespace radio
