#pragma once
#include <string>
#include <cstdint>
#include <algorithm>
#include <cctype>
#define ARDUINOJSON_ENABLE_ARDUINO_STRING 1
class String {
  std::string data_;
 public:
  String() = default;
  String(char ch): data_(1,ch) {}
  String(const char* s):data_(s ? s : "") {}
  String(const std::string& s):data_(s) {}
  explicit String(size_t value):data_(std::to_string(value)) {}
  operator const std::string&() const { return data_; }
  size_t length() const { return data_.size(); }
  const char* c_str() const {return data_.c_str();}
  char operator[](size_t i) const {return data_[i];}
  String& operator+=(char ch) {data_+=ch;return *this;}
  bool reserve(size_t n) { data_.reserve(n); return true; }
  bool concat(const char* s) { data_.append(s); return true; }
  bool isEmpty() const { return data_.empty(); }
  void toLowerCase() { std::transform(data_.begin(), data_.end(), data_.begin(), ::tolower); }
  String operator+(size_t n) const {return data_+std::to_string(n);}
  String operator+(const String& other) const {return data_+other.data_;}
  bool operator==(const String& other) const {return data_==other.data_;}
  bool operator!=(const String& other) const {return !(*this==other);}
};
