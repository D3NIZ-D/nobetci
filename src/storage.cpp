#include "storage.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <ff.h>
#include <sd_diskio.h>

#include "board.h"
#include "text.h"

namespace storage {

Settings settings;
static Preferences prefs;
static SPIClass spi(VSPI);
static bool ready = false;
static uint32_t boot = 0;
static char logPath[40];
static core::TrustedAp list[MAX_TRUSTED];
static int nList = 0;

static bool mount() {
  SD.end();
  spi.begin(board::SD_SCK, board::SD_MISO, board::SD_MOSI, board::SD_CS);
  ready = SD.begin(board::SD_CS, spi, 16000000, "/sd", 4);
  if (!ready) ready = SD.begin(board::SD_CS, spi, 4000000, "/sd", 4);  // old/slow cards
  if (ready && !SD.exists("/nobetci")) SD.mkdir("/nobetci");
  return ready;
}

void begin() {
  prefs.begin("nobetci", false);
  boot = prefs.getUInt("boot", 0) + 1;
  prefs.putUInt("boot", boot);
  snprintf(logPath, sizeof logPath, "/nobetci/events_%05u.csv", unsigned(boot));

  settings.brightness = constrain(prefs.getInt("bright", 100), 20, 100);
  settings.battery = prefs.getBool("bat", false);
  settings.calibrated = prefs.isKey("cal") && prefs.getBytes("cal", settings.cal, sizeof settings.cal) == sizeof settings.cal;

  const size_t got = prefs.isKey("trust") ? prefs.getBytesLength("trust") : 0;
  if (got && got <= sizeof list && got % sizeof(core::TrustedAp) == 0 && prefs.getBytes("trust", list, sizeof list) == got) {
    nList = got / sizeof(core::TrustedAp);
    for (int i = 0; i < nList; i++) list[i].ssid[32] = 0;
  }
  mount();
}

bool sdReady() { return ready; }

void logEvent(const char* type, core::Severity sev, const char* detail) {
  const uint32_t t = millis() / 1000;
  Serial.printf("[%lu s] %s/%s: %s\n", (unsigned long)t, type, core::severityText(sev), detail);
  if (!ready) return;
  File f = SD.open(logPath, FILE_APPEND);
  if (!f) {  // card was removed
    ready = false;
    return;
  }
  if (f.size() == 0) f.print("seconds_since_boot,type,severity,detail\r\n");
  char cell[160];
  core::csvCell(detail, cell, sizeof cell);
  f.printf("%lu,%s,%s,%s\r\n", (unsigned long)t, type, core::severityText(sev), cell);
  f.close();
}

// Every block gets different data, which exposes fake-capacity cards that repeat blocks.
static void fill(uint8_t* b, size_t n, uint32_t seed) {
  uint32_t x = seed * 2654435761u + 1;
  for (size_t i = 0; i < n; i++) {
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    b[i] = x;
  }
}

void sdTest(ui::SdModel& m, Progress cb) {
  static const char* const path = "/nobetci/test.bin";
  constexpr int BLOCK = 4096, BLOCKS = 256;
  m = ui::SdModel();
  if (!mount()) {
    m.state = ui::SdState::NoCard;
    return;
  }
  m.sizeMb = SD.totalBytes() >> 20;
  m.freeMb = (SD.totalBytes() - SD.usedBytes()) >> 20;
  if (m.freeMb < 2) {
    m.state = ui::SdState::Full;
    return;
  }
  uint8_t* buf = static_cast<uint8_t*>(malloc(BLOCK));
  uint8_t* ref = static_cast<uint8_t*>(malloc(BLOCK));
  bool ok = buf && ref;
  const uint32_t seed = esp_random();
  m.state = ui::SdState::Running;
  uint32_t busy = 0;

  File f = ok ? SD.open(path, FILE_WRITE) : File();
  ok = ok && f;
  for (int i = 0; ok && i < BLOCKS; i++) {
    fill(ref, BLOCK, seed + i);
    const uint32_t t = micros();
    ok = f.write(ref, BLOCK) == BLOCK;
    busy += micros() - t;
    if (i % 16 == 0) { m.progress = i * 50 / BLOCKS; cb(m); }
  }
  if (f) f.close();
  if (busy) m.writeKBs = uint64_t(BLOCK) * BLOCKS * 1000 / busy;

  // Remount so the data is read from the card, not from a cache.
  ok = ok && mount();
  busy = 0;
  f = ok ? SD.open(path, FILE_READ) : File();
  ok = ok && f && f.size() == size_t(BLOCK) * BLOCKS;
  for (int i = 0; ok && i < BLOCKS; i++) {
    const uint32_t t = micros();
    ok = f.read(buf, BLOCK) == BLOCK;
    busy += micros() - t;
    fill(ref, BLOCK, seed + i);
    ok = ok && memcmp(buf, ref, BLOCK) == 0;
    if (i % 16 == 0) { m.progress = 50 + i * 50 / BLOCKS; cb(m); }
  }
  if (f) f.close();
  if (busy) m.readKBs = uint64_t(BLOCK) * BLOCKS * 1000 / busy;
  if (ready) SD.remove(path);
  free(buf);
  free(ref);
  m.state = ok ? ui::SdState::Good : ui::SdState::Bad;
}

// The SD library will not format a healthy card, so it is unmounted and the file system is recreated directly.
bool sdFormat() {
  SD.end();
  ready = false;
  spi.begin(board::SD_SCK, board::SD_MISO, board::SD_MOSI, board::SD_CS);
  BYTE* work = static_cast<BYTE*>(malloc(FF_MAX_SS));
  if (!work) return false;
  bool ok = false;
  for (int hz : {16000000, 4000000}) {  // second attempt for old/slow cards
    const uint8_t drive = sdcard_init(board::SD_CS, &spi, hz);
    if (drive == 0xFF) break;
    const char path[3] = {char('0' + drive), ':', 0};
    const MKFS_PARM opt = {BYTE(FM_ANY), 0, 0, 0, 0};
    const FRESULT r = f_mkfs(path, &opt, work, FF_MAX_SS);
    sdcard_uninit(drive);
    ok = r == FR_OK;
    if (ok) break;
    Serial.printf("Format error %d (%d Hz)\n", int(r), hz);
  }
  free(work);
  return ok && mount();
}

void saveSettings() {
  prefs.putInt("bright", settings.brightness);
  prefs.putBool("bat", settings.battery);
  if (settings.calibrated) prefs.putBytes("cal", settings.cal, sizeof settings.cal);
}

int trustedCount() { return nList; }
const core::TrustedAp* trusted() { return list; }

static int find(const core::Ap& a) {
  for (int i = 0; i < nList; i++)
    if (list[i].bssid == a.bssid && strcmp(list[i].ssid, a.ssid) == 0) return i;
  return -1;
}
static void saveTrusted() {
  if (nList) prefs.putBytes("trust", list, nList * sizeof(core::TrustedAp));
  else prefs.remove("trust");
}

bool isTrusted(const core::Ap& a) { return find(a) >= 0; }

bool addTrusted(const core::Ap& a) {
  if (!a.ssid[0] || find(a) >= 0) return true;
  if (nList == MAX_TRUSTED) return false;
  core::TrustedAp& t = list[nList++];
  t = core::TrustedAp();
  strlcpy(t.ssid, a.ssid, sizeof t.ssid);
  t.bssid = a.bssid;
  t.sec = a.sec;
  saveTrusted();
  return true;
}

void removeTrusted(const core::Ap& a) {
  const int i = find(a);
  if (i < 0) return;
  list[i] = list[--nList];
  saveTrusted();
}

void clearTrusted() {
  nList = 0;
  saveTrusted();
}

}  // namespace storage
