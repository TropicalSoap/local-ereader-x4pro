#pragma once

class MDNSClass {
 public:
  bool begin(const char*) { return false; }
  void end() {}
};

extern MDNSClass MDNS;
