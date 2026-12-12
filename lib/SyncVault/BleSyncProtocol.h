#pragma once

// Bluetooth wire protocol, matching the phone side (local-ereader-android,
// docs/SYNC_PLAN.md). Everything wire-specific lives here so it can
// be swapped in one place; the vault files keep their own format.
//
// Single frame: 0x01 + UTF-8 JSON when 1 + len <= mtu - 3.
// Multi frame:  0x81, seq (0-based), total (1..255), JSON slice; reassembled <= 64 KB.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SyncVault.h"

namespace BleSyncProtocol {

constexpr char kServiceUuid[] = "7e4a0001-5b9c-4c3f-9d72-4e2b8c1f0a00";
constexpr char kSpotPushUuid[] = "7e4a0002-5b9c-4c3f-9d72-4e2b8c1f0a00";
constexpr char kSpotQueryUuid[] = "7e4a0003-5b9c-4c3f-9d72-4e2b8c1f0a00";
constexpr char kSpotResultUuid[] = "7e4a0004-5b9c-4c3f-9d72-4e2b8c1f0a00";
// Pair mode advertises kServiceUuid plus the name, for a
// CompanionDeviceManager filter (PROPOSED, not in the phone doc yet).
constexpr uint16_t kMinMtu = 247;
constexpr uint8_t kSingle = 0x01;
constexpr uint8_t kMulti = 0x81;
constexpr size_t kMaxMessage = 64 * 1024;
constexpr char kDeviceName[] = "Xteink X4 Pro";

// Vault spot -> phone JSON {docId, progress, percentage, spineIndex,
// pageInSection, timestamp, device, deviceId, counter} (no "v").
bool spotToJson(const SyncVault::Spot& spot, std::string& out);
// Phone JSON -> vault spot. nullopt if fields are missing or invalid.
std::optional<SyncVault::Spot> spotFromJson(std::string_view json);
std::string queryJson(std::string_view docId);

// Splits a JSON message into frames for an ATT MTU. Empty if it cannot fit.
std::vector<std::string> frame(std::string_view json, uint16_t mtu);

// Collects frames until a whole message is ready.
class Reassembler {
 public:
  enum class State : uint8_t { NeedMore, Done, Bad };
  State add(std::string_view frame);
  const std::string& message() const { return msg_; }

 private:
  std::string msg_;
  uint8_t next_ = 0;
  uint8_t total_ = 0;
};

struct Result {
  enum class Status : uint8_t { Ok, NotFound, Bad } status = Status::Bad;
  bool phoneAhead = false;
  SyncVault::Spot spot;  // valid when Ok
};
Result parseResult(std::string_view json);

}  // namespace BleSyncProtocol
