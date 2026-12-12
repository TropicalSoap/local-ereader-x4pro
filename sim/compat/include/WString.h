#pragma once

#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>

// Enough of Arduino's String for the reader. Backed by std::string so it does
// not allocate a second heap model.
class String {
 public:
  String() = default;
  String(const char* text) : data_(text ? text : "") {}
  String(const char* text, unsigned int length) : data_(text ? text : "", text ? length : 0) {}
  explicit String(const std::string& text) : data_(text) {}
  String(char c) : data_(1, c) {}
  String(int value) : data_(std::to_string(value)) {}
  String(long value) : data_(std::to_string(value)) {}
  String(unsigned int value) : data_(std::to_string(value)) {}
  String(unsigned long value) : data_(std::to_string(value)) {}
  String(long long value) : data_(std::to_string(value)) {}
  String(unsigned long long value) : data_(std::to_string(value)) {}
  String(float value) : data_(std::to_string(value)) {}
  String(double value) : data_(std::to_string(value)) {}

  const char* c_str() const { return data_.c_str(); }
  size_t length() const { return data_.size(); }
  bool isEmpty() const { return data_.empty(); }
  void reserve(size_t n) { data_.reserve(n); }
  void clear() { data_.clear(); }

  char charAt(unsigned int index) const { return index < data_.size() ? data_[index] : '\0'; }
  void setCharAt(unsigned int index, char c) {
    if (index < data_.size()) data_[index] = c;
  }
  char operator[](unsigned int index) const { return charAt(index); }
  char& operator[](unsigned int index) { return data_[index]; }

  String& operator=(const char* text) {
    data_ = text ? text : "";
    return *this;
  }
  String& operator=(const String& other) = default;
  String& operator+=(const String& other) {
    data_ += other.data_;
    return *this;
  }
  String& operator+=(const char* text) {
    if (text) data_ += text;
    return *this;
  }
  String& operator+=(char c) {
    data_.push_back(c);
    return *this;
  }

  bool startsWith(const String& prefix) const { return data_.rfind(prefix.data_, 0) == 0; }
  bool startsWith(const char* prefix) const { return prefix && data_.rfind(prefix, 0) == 0; }
  bool endsWith(const String& suffix) const {
    return data_.size() >= suffix.data_.size() &&
           data_.compare(data_.size() - suffix.data_.size(), suffix.data_.size(), suffix.data_) == 0;
  }
  bool endsWith(const char* suffix) const {
    if (!suffix) return false;
    const size_t n = std::strlen(suffix);
    return data_.size() >= n && data_.compare(data_.size() - n, n, suffix) == 0;
  }

  int indexOf(char c, unsigned int from = 0) const {
    const auto pos = data_.find(c, from);
    return pos == std::string::npos ? -1 : static_cast<int>(pos);
  }
  int indexOf(const char* text, unsigned int from = 0) const {
    if (!text) return -1;
    const auto pos = data_.find(text, from);
    return pos == std::string::npos ? -1 : static_cast<int>(pos);
  }
  int indexOf(const String& text, unsigned int from = 0) const { return indexOf(text.c_str(), from); }
  int lastIndexOf(char c) const {
    const auto pos = data_.rfind(c);
    return pos == std::string::npos ? -1 : static_cast<int>(pos);
  }

  String substring(unsigned int from) const {
    if (from >= data_.size()) return String();
    return String(data_.substr(from));
  }
  String substring(unsigned int from, unsigned int to) const {
    if (from >= data_.size() || from >= to) return String();
    if (to > data_.size()) to = static_cast<unsigned int>(data_.size());
    return String(data_.substr(from, to - from));
  }

  long toInt() const { return std::strtol(data_.c_str(), nullptr, 10); }
  float toFloat() const { return std::strtof(data_.c_str(), nullptr); }

  bool equals(const String& other) const { return data_ == other.data_; }
  bool equals(const char* text) const { return text && data_ == text; }
  bool equalsIgnoreCase(const String& other) const {
    if (data_.size() != other.data_.size()) return false;
    for (size_t i = 0; i < data_.size(); ++i) {
      if (std::tolower(static_cast<unsigned char>(data_[i])) !=
          std::tolower(static_cast<unsigned char>(other.data_[i])))
        return false;
    }
    return true;
  }

  void trim() {
    size_t start = 0;
    while (start < data_.size() && std::isspace(static_cast<unsigned char>(data_[start]))) ++start;
    size_t end = data_.size();
    while (end > start && std::isspace(static_cast<unsigned char>(data_[end - 1]))) --end;
    data_ = data_.substr(start, end - start);
  }
  void toLowerCase() {
    for (char& c : data_) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  void toUpperCase() {
    for (char& c : data_) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  void replace(const String& find, const String& replaceWith) {
    if (find.data_.empty()) return;
    size_t pos = 0;
    while ((pos = data_.find(find.data_, pos)) != std::string::npos) {
      data_.replace(pos, find.data_.size(), replaceWith.data_);
      pos += replaceWith.data_.size();
    }
  }

  bool concat(const String& other) {
    data_ += other.data_;
    return true;
  }
  bool concat(const char* text) {
    if (text) data_ += text;
    return true;
  }

  bool operator==(const String& other) const { return data_ == other.data_; }
  bool operator!=(const String& other) const { return data_ != other.data_; }
  bool operator<(const String& other) const { return data_ < other.data_; }
  bool operator==(const char* text) const { return text && data_ == text; }
  bool operator!=(const char* text) const { return !(*this == text); }

  const std::string& std() const { return data_; }

 private:
  std::string data_;
};

inline String operator+(const String& a, const String& b) {
  String out = a;
  out += b;
  return out;
}
inline String operator+(const String& a, const char* b) {
  String out = a;
  out += b;
  return out;
}
inline String operator+(const char* a, const String& b) {
  String out(a);
  out += b;
  return out;
}
inline String operator+(const String& a, char b) {
  String out = a;
  out += b;
  return out;
}
inline bool operator==(const char* a, const String& b) { return b == a; }
inline bool operator!=(const char* a, const String& b) { return b != a; }
