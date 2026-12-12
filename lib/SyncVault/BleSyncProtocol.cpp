#include "BleSyncProtocol.h"

#include <ArduinoJson.h>

#include <cmath>

namespace BleSyncProtocol {

bool spotToJson(const SyncVault::Spot& s, std::string& out) {
  if (!SyncVault::isDocId(s.id)) return false;
  JsonDocument doc;
  doc["docId"] = s.id;
  // TXT/XTC have no xpointer; the phone's translator still wants one.
  doc["progress"] = s.progress.empty() ? std::string("/body/DocFragment[1]/body/p[1]") : s.progress;
  doc["percentage"] = std::round(s.pct * 10000.0) / 10000.0;
  doc["spineIndex"] = s.spine;
  doc["pageInSection"] = s.page;
  doc["timestamp"] = s.upd;
  doc["device"] = kDeviceName;
  doc["deviceId"] = s.by;
  doc["counter"] = s.n;
  out.clear();
  serializeJson(doc, out);
  return true;
}

std::optional<SyncVault::Spot> spotFromJson(std::string_view json) {
  JsonDocument doc;
  if (json.size() > kMaxMessage || deserializeJson(doc, json.data(), json.size()) != DeserializationError::Ok) {
    return std::nullopt;
  }
  if (!doc["docId"].is<const char*>() || !doc["percentage"].is<double>() || !doc["deviceId"].is<const char*>()) {
    return std::nullopt;
  }
  SyncVault::Spot s;
  s.id = doc["docId"].as<const char*>();
  s.progress = doc["progress"] | "";
  s.pct = std::round(doc["percentage"].as<double>() * 10000.0) / 10000.0;
  s.spine = doc["spineIndex"] | 0;
  s.page = doc["pageInSection"] | 0;
  s.upd = doc["timestamp"] | 0u;
  s.by = doc["deviceId"].as<const char*>();
  s.n = doc["counter"] | static_cast<uint64_t>(0);
  if (!SyncVault::isDocId(s.id) || !std::isfinite(s.pct) || s.pct < 0 || s.pct > 1 || s.by.empty() ||
      s.by.size() > 32 || s.progress.size() > 256 || s.spine < 0 || s.page < 0) {
    return std::nullopt;
  }
  return s;
}

std::string queryJson(std::string_view docId) {
  JsonDocument doc;
  doc["docId"] = docId;
  std::string out;
  serializeJson(doc, out);
  return out;
}

std::vector<std::string> frame(std::string_view json, uint16_t mtu) {
  std::vector<std::string> frames;
  if (mtu < 23 || json.size() > kMaxMessage) return frames;
  const size_t room = static_cast<size_t>(mtu) - 3;
  if (1 + json.size() <= room) {
    frames.emplace_back(1, static_cast<char>(kSingle));
    frames.back().append(json.data(), json.size());
    return frames;
  }
  const size_t slice = room - 3;
  const size_t total = (json.size() + slice - 1) / slice;
  if (total > 255) return frames;
  for (size_t i = 0; i < total; ++i) {
    std::string f;
    f.push_back(static_cast<char>(kMulti));
    f.push_back(static_cast<char>(i));
    f.push_back(static_cast<char>(total));
    f.append(json.substr(i * slice, slice));
    frames.push_back(std::move(f));
  }
  return frames;
}

Reassembler::State Reassembler::add(std::string_view f) {
  if (f.empty()) return State::Bad;
  const auto kind = static_cast<uint8_t>(f[0]);
  if (kind == kSingle) {
    msg_.assign(f.substr(1));
    next_ = total_ = 0;
    return State::Done;
  }
  if (kind != kMulti || f.size() < 3) return State::Bad;
  const auto seq = static_cast<uint8_t>(f[1]);
  const auto total = static_cast<uint8_t>(f[2]);
  if (total == 0) return State::Bad;
  if (seq == 0) {
    msg_.clear();
    next_ = 0;
    total_ = total;
  }
  if (seq != next_ || total != total_ || msg_.size() + f.size() - 3 > kMaxMessage) {
    msg_.clear();
    next_ = total_ = 0;
    return State::Bad;
  }
  msg_.append(f.substr(3));
  if (++next_ == total_) return State::Done;
  return State::NeedMore;
}

Result parseResult(std::string_view json) {
  Result r;
  JsonDocument doc;
  if (json.size() > kMaxMessage || deserializeJson(doc, json.data(), json.size()) != DeserializationError::Ok) {
    return r;
  }
  const char* status = doc["status"] | "";
  if (std::string_view(status) == "not_found") {
    r.status = Result::Status::NotFound;
    return r;
  }
  if (std::string_view(status) != "ok") return r;
  auto spot = spotFromJson(json);
  if (!spot) return r;
  r.status = Result::Status::Ok;
  r.phoneAhead = doc["phoneAhead"] | false;
  r.spot = std::move(*spot);
  return r;
}

}  // namespace BleSyncProtocol
