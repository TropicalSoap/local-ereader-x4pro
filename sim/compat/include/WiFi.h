#pragma once

#include <cstdint>
#include <cstdio>

#include "WString.h"

enum wifi_mode_t : int {
  WIFI_MODE_NULL = 0,
  WIFI_MODE_STA = 1,
  WIFI_MODE_AP = 2,
  WIFI_MODE_APSTA = 3,
};

#ifndef WIFI_OFF
#define WIFI_OFF WIFI_MODE_NULL
#endif
#ifndef WIFI_STA
#define WIFI_STA WIFI_MODE_STA
#endif
#ifndef WIFI_AP
#define WIFI_AP WIFI_MODE_AP
#endif

enum wl_status_t : int {
  WL_IDLE_STATUS = 0,
  WL_NO_SSID_AVAIL = 1,
  WL_SCAN_COMPLETED = 2,
  WL_CONNECTED = 3,
  WL_CONNECT_FAILED = 4,
  WL_CONNECTION_LOST = 5,
  WL_DISCONNECTED = 6,
};

enum wifi_auth_mode_t : int { WIFI_AUTH_OPEN = 0, WIFI_AUTH_WPA2_PSK = 3 };

// scanComplete() sentinels and connect-scan policy values used by the Wi-Fi screen.
constexpr int16_t WIFI_SCAN_RUNNING = -1;
constexpr int16_t WIFI_SCAN_FAILED = -2;
constexpr int WIFI_ALL_CHANNEL_SCAN = 1;
constexpr int WIFI_CONNECT_AP_BY_SIGNAL = 1;

class IPAddress {
 public:
  IPAddress() = default;
  IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) : octets_{a, b, c, d} {}
  uint8_t operator[](int index) const { return octets_[index]; }
  bool operator==(const IPAddress& other) const {
    for (int i = 0; i < 4; ++i)
      if (octets_[i] != other.octets_[i]) return false;
    return true;
  }
  bool operator!=(const IPAddress& other) const { return !(*this == other); }
  String toString() const {
    char buf[16];
    snprintf(buf, sizeof(buf), "%u.%u.%u.%u", octets_[0], octets_[1], octets_[2], octets_[3]);
    return String(buf);
  }

 private:
  uint8_t octets_[4] = {0, 0, 0, 0};
};

class WiFiClass {
 public:
  void mode(wifi_mode_t mode) { mode_ = mode; }
  wifi_mode_t getMode() const { return mode_; }
  wl_status_t status() const { return WL_DISCONNECTED; }
  bool disconnect(bool = false, bool = false) { return true; }
  void setSleep(bool) {}
  void setAutoReconnect(bool) {}
  void persistent(bool) {}
  void setHostname(const char*) {}
  String getHostname() const { return "aurelius-sim"; }
  bool begin(const char*, const char* = nullptr) { return false; }
  bool softAP(const char*, const char* = nullptr, int = 1, bool = false, int = 4) { return false; }
  void softAPdisconnect(bool = false) {}
  int softAPgetStationNum() const { return 0; }
  IPAddress localIP() const { return IPAddress(0, 0, 0, 0); }
  IPAddress softAPIP() const { return IPAddress(192, 168, 4, 1); }
  int32_t RSSI() const { return 0; }
  int32_t RSSI(int) const { return 0; }
  String SSID() const { return String(); }
  String SSID(int) const { return String(); }
  uint8_t* BSSID(uint8_t* out = nullptr) const {
    static uint8_t zero[6] = {};
    if (out) {
      for (int i = 0; i < 6; ++i) out[i] = 0;
      return out;
    }
    return zero;
  }
  int32_t channel() const { return 0; }
  wifi_auth_mode_t encryptionType(int) const { return WIFI_AUTH_OPEN; }
  String macAddress() const { return "02:00:00:00:00:01"; }
  int16_t scanNetworks(bool = false) { return 0; }
  int16_t scanComplete() const { return 0; }
  void scanDelete() {}
  void setScanMethod(int) {}
  void setSortMethod(int) {}

 private:
  wifi_mode_t mode_ = WIFI_MODE_NULL;
};

extern WiFiClass WiFi;
