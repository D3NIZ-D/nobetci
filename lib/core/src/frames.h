// 802.11 frame header parsing. No Arduino dependency, tested on a PC.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace core {

enum class FrameType : uint8_t { Mgmt = 0, Ctrl = 1, Data = 2, Ext = 3 };

constexpr uint8_t SUB_PROBE_RESP = 5;
constexpr uint8_t SUB_BEACON = 8;
constexpr uint8_t SUB_DISASSOC = 10;
constexpr uint8_t SUB_DEAUTH = 12;

struct Mac {
  uint8_t b[6];
  bool operator==(const Mac& o) const;
  bool isBroadcast() const;
  bool isMulticast() const { return b[0] & 0x01; }
  // Randomised addresses used by phones: they carry no vendor information.
  bool isLocal() const { return b[0] & 0x02; }
  void format(char out[18]) const;
};

struct Frame {
  FrameType type;
  uint8_t subtype;
  Mac dst;     // address 1
  Mac src;     // address 2: the transmitter
  Mac bssid;   // address 3 (BSSID in management frames)
  bool toDs, fromDs;  // data: station to network / network to station
  uint16_t reason;  // deauth/disassoc only, 0 when encrypted
  bool isDeauth() const {
    return type == FrameType::Mgmt && (subtype == SUB_DEAUTH || subtype == SUB_DISASSOC);
  }
};

// Parses management and data frames. Returns false for short, malformed or control frames.
bool parseFrame(const uint8_t* p, size_t len, Frame& out);

// Raw network name from a beacon/probe response. Returns 0 if missing or hidden.
size_t frameSsid(const uint8_t* p, size_t len, const char*& ssid);

const char* reasonText(uint16_t reason);

}  // namespace core
