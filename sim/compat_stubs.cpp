#include <Arduino.h>
#include <ESPmDNS.h>
#include <MD5Builder.h>
#include <SPI.h>
#include <WiFi.h>
#include <Wire.h>
#include <base64.h>
#include <esp_efuse.h>
#include <esp_http_client.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace {
const std::chrono::steady_clock::time_point kBoot = std::chrono::steady_clock::now();
}

unsigned long millis() {
  return static_cast<unsigned long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - kBoot).count());
}

unsigned long micros() {
  return static_cast<unsigned long>(
      std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - kBoot).count());
}

void delay(unsigned long ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void delayMicroseconds(unsigned int us) { std::this_thread::sleep_for(std::chrono::microseconds(us)); }
void yield() { std::this_thread::yield(); }
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}
int digitalRead(uint8_t) { return HIGH; }
void enableLoopWDT() {}
void feedLoopWDT() {}

HardwareSerial Serial;
WiFiClass WiFi;
MDNSClass MDNS;
SPIClass SPI;
TwoWire Wire;

uint32_t EspClass::getFreeHeap() const { return 200000000; }
uint32_t EspClass::getMaxAllocHeap() const { return 64000000; }
uint32_t EspClass::getMinFreeHeap() const { return 180000000; }
uint32_t EspClass::getFreePsram() const { return 8000000; }
uint32_t EspClass::getPsramSize() const { return 8000000; }
uint32_t EspClass::getFlashChipSize() const { return 16 * 1024 * 1024; }
uint32_t EspClass::getChipRevision() const { return 0; }
const char* EspClass::getChipModel() const { return "host-sim"; }
void EspClass::restart() {
  std::fprintf(stderr, "sim: ESP.restart() is not a reboot; exiting\n");
  std::fflush(stderr);
  std::_Exit(0);
}
EspClass ESP;

esp_reset_reason_t esp_reset_reason() { return ESP_RST_POWERON; }
void esp_restart() { ESP.restart(); }
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause() { return ESP_SLEEP_WAKEUP_UNDEFINED; }

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t*) { return nullptr; }
esp_err_t esp_http_client_set_header(esp_http_client_handle_t, const char*, const char*) { return ESP_FAIL; }
esp_err_t esp_http_client_delete_header(esp_http_client_handle_t, const char*) { return ESP_FAIL; }
esp_err_t esp_http_client_get_url(esp_http_client_handle_t, char*, const int) { return ESP_FAIL; }
esp_err_t esp_http_client_open(esp_http_client_handle_t, int) { return ESP_FAIL; }
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t) { return -1; }
int esp_http_client_get_status_code(esp_http_client_handle_t) { return 0; }
esp_err_t esp_http_client_set_redirection(esp_http_client_handle_t) { return ESP_FAIL; }
esp_err_t esp_http_client_close(esp_http_client_handle_t) { return ESP_FAIL; }
int esp_http_client_read(esp_http_client_handle_t, char*, int) { return -1; }
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t) { return false; }
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t) { return ESP_OK; }

const esp_partition_t* esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char*) {
  return nullptr;
}
esp_err_t esp_partition_read(const esp_partition_t*, size_t, void*, size_t) { return ESP_FAIL; }
esp_err_t esp_partition_write(const esp_partition_t*, size_t, const void*, size_t) { return ESP_FAIL; }
esp_err_t esp_partition_erase_range(const esp_partition_t*, size_t, size_t) { return ESP_FAIL; }
const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) { return nullptr; }
const esp_partition_t* esp_ota_get_running_partition() { return nullptr; }
esp_err_t esp_ota_begin(const esp_partition_t*, size_t, esp_ota_handle_t*) { return ESP_FAIL; }
esp_err_t esp_ota_write(esp_ota_handle_t, const void*, size_t) { return ESP_FAIL; }
esp_err_t esp_ota_end(esp_ota_handle_t) { return ESP_FAIL; }
esp_err_t esp_ota_abort(esp_ota_handle_t) { return ESP_FAIL; }
esp_err_t esp_ota_set_boot_partition(const esp_partition_t*) { return ESP_FAIL; }

const esp_efuse_desc_t* ESP_EFUSE_USER_DATA[] = {nullptr};
esp_err_t esp_efuse_read_field_blob(const esp_efuse_desc_t*[], void*, size_t) { return ESP_FAIL; }

uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t* buf, uint32_t len) {
  crc = ~crc;
  for (uint32_t i = 0; i < len; ++i) {
    crc ^= buf[i];
    for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1u));
  }
  return ~crc;
}

namespace {
int base64Value(unsigned char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}
}  // namespace

int mbedtls_base64_decode(unsigned char* dst, size_t dlen, size_t* olen, const unsigned char* src, size_t slen) {
  if (!olen) return -1;
  size_t need = slen / 4 * 3;
  if (slen >= 1 && src[slen - 1] == '=') need--;
  if (slen >= 2 && src[slen - 2] == '=') need--;
  *olen = need;
  if (!dst || dlen < need) return MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL;
  size_t out = 0;
  uint32_t acc = 0;
  int bits = 0;
  for (size_t i = 0; i < slen; ++i) {
    if (src[i] == '=' || src[i] == '\n' || src[i] == '\r') continue;
    const int v = base64Value(src[i]);
    if (v < 0) return MBEDTLS_ERR_BASE64_INVALID_CHARACTER;
    acc = (acc << 6) | static_cast<uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      dst[out++] = static_cast<unsigned char>((acc >> bits) & 0xFF);
    }
  }
  *olen = out;
  return 0;
}

int mbedtls_base64_encode(unsigned char* dst, size_t dlen, size_t* olen, const unsigned char* src, size_t slen) {
  static const char* kTable = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const size_t need = 4 * ((slen + 2) / 3);
  if (olen) *olen = need;
  if (!dst || dlen < need) return MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL;
  size_t out = 0;
  for (size_t i = 0; i < slen; i += 3) {
    const uint32_t b0 = src[i];
    const uint32_t b1 = i + 1 < slen ? src[i + 1] : 0;
    const uint32_t b2 = i + 2 < slen ? src[i + 2] : 0;
    const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
    dst[out++] = kTable[(triple >> 18) & 63];
    dst[out++] = kTable[(triple >> 12) & 63];
    dst[out++] = i + 1 < slen ? kTable[(triple >> 6) & 63] : '=';
    dst[out++] = i + 2 < slen ? kTable[triple & 63] : '=';
  }
  return 0;
}

namespace base64 {
String encode(const uint8_t* data, size_t length) {
  if (!data || length == 0) return String();
  const size_t need = 4 * ((length + 2) / 3);
  String out;
  out.reserve(need + 1);
  unsigned char buffer[8];
  // Encode in small groups so the stack stays tiny.
  for (size_t i = 0; i < length; i += 3) {
    const size_t n = length - i > 3 ? 3 : length - i;
    size_t olen = 0;
    mbedtls_base64_encode(buffer, sizeof(buffer), &olen, data + i, n);
    buffer[olen] = 0;
    out += reinterpret_cast<char*>(buffer);
  }
  return out;
}
String encode(const char* text) {
  if (!text) return String();
  return encode(reinterpret_cast<const uint8_t*>(text), std::strlen(text));
}
}  // namespace base64

namespace {
uint32_t md5F(uint32_t x, uint32_t y, uint32_t z) { return (x & y) | (~x & z); }
uint32_t md5G(uint32_t x, uint32_t y, uint32_t z) { return (x & z) | (y & ~z); }
uint32_t md5H(uint32_t x, uint32_t y, uint32_t z) { return x ^ y ^ z; }
uint32_t md5I(uint32_t x, uint32_t y, uint32_t z) { return y ^ (x | ~z); }
uint32_t md5Rot(uint32_t x, uint32_t n) { return (x << n) | (x >> (32 - n)); }

void md5Step(uint32_t state[4], const uint8_t block[64]) {
  static const uint32_t k[64] = {
      0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
      0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
      0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
      0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
      0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
      0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
      0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
      0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
  static const uint32_t s[64] = {7,  12, 17, 22, 7,  12, 17, 22, 7,  12, 17, 22, 7,  12, 17, 22, 5,  9,  14, 20, 5,  9,
                                 14, 20, 5,  9,  14, 20, 5,  9,  14, 20, 4,  11, 16, 23, 4,  11, 16, 23, 4,  11, 16, 23,
                                 4,  11, 16, 23, 6,  10, 15, 21, 6,  10, 15, 21, 6,  10, 15, 21, 6,  10, 15, 21};
  uint32_t w[16];
  for (int i = 0; i < 16; ++i) {
    w[i] = static_cast<uint32_t>(block[i * 4]) | (static_cast<uint32_t>(block[i * 4 + 1]) << 8) |
           (static_cast<uint32_t>(block[i * 4 + 2]) << 16) | (static_cast<uint32_t>(block[i * 4 + 3]) << 24);
  }
  uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
  for (int i = 0; i < 64; ++i) {
    uint32_t f = 0, g = 0;
    if (i < 16) {
      f = md5F(b, c, d);
      g = i;
    } else if (i < 32) {
      f = md5G(b, c, d);
      g = (5 * i + 1) % 16;
    } else if (i < 48) {
      f = md5H(b, c, d);
      g = (3 * i + 5) % 16;
    } else {
      f = md5I(b, c, d);
      g = (7 * i) % 16;
    }
    const uint32_t tmp = d;
    d = c;
    c = b;
    b = b + md5Rot(a + f + k[i] + w[g], s[i]);
    a = tmp;
  }
  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
}
}  // namespace

void MD5Builder::begin() {
  state_[0] = 0x67452301;
  state_[1] = 0xefcdab89;
  state_[2] = 0x98badcfe;
  state_[3] = 0x10325476;
  bitCount_ = 0;
  done_ = false;
  std::memset(buffer_, 0, sizeof(buffer_));
}

void MD5Builder::add(const uint8_t* data, size_t len) {
  size_t offset = (bitCount_ / 8) % 64;
  bitCount_ += static_cast<uint64_t>(len) * 8;
  while (len > 0) {
    const size_t n = len < 64 - offset ? len : 64 - offset;
    std::memcpy(buffer_ + offset, data, n);
    offset += n;
    data += n;
    len -= n;
    if (offset == 64) {
      md5Step(state_, buffer_);
      offset = 0;
    }
  }
}

void MD5Builder::add(const char* text) {
  if (text) add(reinterpret_cast<const uint8_t*>(text), std::strlen(text));
}

void MD5Builder::calculate() {
  uint8_t block[64];
  const size_t offset = (bitCount_ / 8) % 64;
  std::memcpy(block, buffer_, offset);
  block[offset] = 0x80;
  if (offset + 1 > 56) {
    std::memset(block + offset + 1, 0, 64 - (offset + 1));
    md5Step(state_, block);
    std::memset(block, 0, 56);
  } else {
    std::memset(block + offset + 1, 0, 56 - (offset + 1));
  }
  for (int i = 0; i < 8; ++i) block[56 + i] = static_cast<uint8_t>((bitCount_ >> (8 * i)) & 0xFF);
  md5Step(state_, block);
  for (int i = 0; i < 4; ++i) {
    digest_[i * 4] = static_cast<uint8_t>(state_[i] & 0xFF);
    digest_[i * 4 + 1] = static_cast<uint8_t>((state_[i] >> 8) & 0xFF);
    digest_[i * 4 + 2] = static_cast<uint8_t>((state_[i] >> 16) & 0xFF);
    digest_[i * 4 + 3] = static_cast<uint8_t>((state_[i] >> 24) & 0xFF);
  }
  done_ = true;
}

String MD5Builder::toString() const {
  char hex[33];
  for (int i = 0; i < 16; ++i) std::snprintf(hex + i * 2, 3, "%02x", digest_[i]);
  return String(hex);
}

void mbedtls_sha256_init(mbedtls_sha256_context* ctx) {
  if (ctx) std::memset(ctx, 0, sizeof(*ctx));
}
void mbedtls_sha256_free(mbedtls_sha256_context* ctx) {
  if (ctx) std::memset(ctx, 0, sizeof(*ctx));
}
int mbedtls_sha256_starts(mbedtls_sha256_context* ctx, int is224) {
  if (ctx) ctx->is224 = is224;
  return 0;
}
int mbedtls_sha256_update(mbedtls_sha256_context*, const unsigned char*, size_t) { return 0; }
int mbedtls_sha256_finish(mbedtls_sha256_context*, unsigned char output[32]) {
  if (output) std::memset(output, 0, 32);
  return 0;
}
