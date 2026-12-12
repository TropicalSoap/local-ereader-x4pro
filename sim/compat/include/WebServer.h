#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

#include "NetworkClient.h"
#include "WString.h"

enum HTTPMethod : int {
  HTTP_ANY = 0,
  HTTP_GET = 1,
  HTTP_POST = 2,
  HTTP_PUT = 3,
  HTTP_DELETE = 4,
  HTTP_HEAD = 5,
  HTTP_OPTIONS = 6,
  HTTP_PROPFIND = 7,
  HTTP_MKCOL = 8,
  HTTP_MOVE = 9,
  HTTP_COPY = 10,
  HTTP_LOCK = 11,
  HTTP_UNLOCK = 12,
};

#ifndef CONTENT_LENGTH_UNKNOWN
#define CONTENT_LENGTH_UNKNOWN ((size_t)-1)
#endif

enum HTTPUploadStatus { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
enum HTTPRawStatus { RAW_START, RAW_WRITE, RAW_END, RAW_ABORTED };

struct HTTPUpload {
  HTTPUploadStatus status = UPLOAD_FILE_START;
  String filename;
  String name;
  String type;
  size_t totalSize = 0;
  size_t currentSize = 0;
  uint8_t buf[2048] = {};
};

struct HTTPRaw {
  HTTPRawStatus status = RAW_START;
  size_t totalSize = 0;
  size_t currentSize = 0;
  uint8_t* buf = nullptr;
};

class WebServer;

class RequestHandler {
 public:
  virtual ~RequestHandler() = default;
  virtual bool canHandle(WebServer& server, HTTPMethod method, const String& uri) {
    (void)server;
    (void)method;
    (void)uri;
    return false;
  }
  virtual bool canRaw(WebServer& server, const String& uri) {
    (void)server;
    (void)uri;
    return false;
  }
  virtual void raw(WebServer& server, const String& uri, HTTPRaw& raw) {
    (void)server;
    (void)uri;
    (void)raw;
  }
  virtual bool handle(WebServer& server, HTTPMethod method, const String& uri) {
    (void)server;
    (void)method;
    (void)uri;
    return false;
  }
};

// The host build never serves HTTP. The class exists so the web-server
// activity still links; every method is a no-op.
class WebServer {
 public:
  explicit WebServer(uint16_t port = 80) : port_(port) {}
  void begin() {}
  void stop() {}
  void handleClient() {}
  void enableCORS(bool) {}
  void collectHeaders(const char* const*, size_t) {}
  void addHandler(RequestHandler*) {}
  void onNotFound(std::function<void()> handler) { notFound_ = std::move(handler); }

  template <typename Handler>
  void on(const char*, HTTPMethod, Handler handler) {
    (void)handler;
  }
  template <typename Handler, typename Upload>
  void on(const char*, HTTPMethod, Handler handler, Upload upload) {
    (void)handler;
    (void)upload;
  }

  HTTPMethod method() const { return HTTP_GET; }
  String uri() const { return String(); }
  bool hasArg(const char*) const { return false; }
  bool hasArg(const String&) const { return false; }
  String arg(const char*) const { return String(); }
  String arg(const String&) const { return String(); }
  String arg(int) const { return String(); }
  int args() const { return 0; }
  String header(const char*) const { return String(); }
  String header(const String&) const { return String(); }
  HTTPUpload& upload() { return upload_; }
  NetworkClient client() { return NetworkClient(); }
  int clientContentLength() const { return 0; }
  static String urlDecode(const String& text) { return text; }

  void send(int, const char* = nullptr, const String& = String()) {}
  void send(int, const char*, const char*) {}
  void send(int, const String&, const String&) {}
  void send_P(int, const char*, const char*, size_t) {}
  void sendContent(const String&) {}
  void sendContent(const char*) {}
  void sendHeader(const String&, const String&, bool = false) {}
  void sendHeader(const char*, const char*, bool = false) {}
  void setContentLength(size_t) {}

 private:
  uint16_t port_;
  HTTPUpload upload_;
  std::function<void()> notFound_;
};
