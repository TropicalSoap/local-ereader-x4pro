#pragma once

// Host stand-in for FreeInk's header-only HTTPS client. The simulator has no
// network stack, so every request fails. Callers already treat a negative
// status as a transport error.

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace freeink {

class SecureHttpClient {
 public:
  void setInsecure() {}
  void setCACert(const char*) {}
  void setTimeout(uint32_t) {}
  void setUserAgent(const std::string&) {}
  void setBasicAuth(const std::string&, const std::string&) {}
  void clearBasicAuth() {}
  void setReuse(bool) {}
  void setFollowRedirects(int) {}
  void setAllowRedirectDowngrade(bool) {}

  template <typename Progress>
  void setProgressCallback(const Progress&) {}

  bool begin(const std::string& url) { return url.find("://") != std::string::npos; }
  void end() {}
  void addHeader(const std::string&, const std::string&) {}

  int GET() { return -1; }
  template <typename DataCb, typename AbortCb>
  int GET(const DataCb&, const AbortCb&) {
    return -1;
  }
  int POST(const std::string&) { return -1; }
  int sendRequest(const char*, const std::string&) { return -1; }
  int sendRequest(const char*, const uint8_t*, size_t) { return -1; }

  const std::string& getString() const { return body_; }
  int getStatus() const { return -1; }
  int getSize() const { return 0; }
  bool responseComplete() const { return false; }
  bool callbackAborted() const { return false; }
  bool aborted() const { return false; }
  bool hasContentLength() const { return false; }
  size_t getContentLength() const { return 0; }
  std::string getHeader(const std::string&) const { return {}; }
  std::vector<std::pair<std::string, std::string>> getHeaders() const { return {}; }

  static bool resolveUrl(const std::string& baseUrl, const std::string& location, std::string& resolved) {
    if (location.find("://") != std::string::npos) {
      resolved = location;
      return true;
    }
    if (!location.empty() && location[0] == '/') {
      const size_t scheme = baseUrl.find("://");
      if (scheme == std::string::npos) return false;
      const size_t host = scheme + 3;
      const size_t slash = baseUrl.find('/', host);
      resolved = (slash == std::string::npos ? baseUrl : baseUrl.substr(0, slash)) + location;
      return true;
    }
    return false;
  }

  static bool tls13Available() { return false; }

 private:
  std::string body_;
};

}  // namespace freeink
