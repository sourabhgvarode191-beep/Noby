#pragma once
#include "Arduino.h"
#include <map>
struct File {
  std::string* data = nullptr;
  bool writeMode = false;
  operator bool() const { return data != nullptr; }
  size_t print(const String& s) { if (!data) return 0; *data += s; return s.size(); }
  void flush() {}
  void close() { data = nullptr; }
  String readString() { return data ? String(*data) : String(""); }
};
struct MockLittleFS {
  std::map<std::string, std::string> files;
  bool begin(bool = false) { return true; }
  bool exists(const char* p) { return files.count(p) > 0; }
  bool exists(const String& p) { return exists(p.c_str()); }
  File open(const char* p, const char* mode) {
    File f;
    if (mode && mode[0] == 'w') { files[p] = ""; f.data = &files[p]; f.writeMode = true; }
    else if (files.count(p)) { f.data = &files[p]; }
    return f;
  }
  File open(const String& p, const char* mode) { return open(p.c_str(), mode); }
  bool remove(const char* p) { return files.erase(p) > 0; }
  bool remove(const String& p) { return remove(p.c_str()); }
  bool rename(const char* a, const char* b) {
    if (!files.count(a)) return false;
    files[b] = files[a];
    files.erase(a);
    return true;
  }
  bool rename(const String& a, const String& b) { return rename(a.c_str(), b.c_str()); }
};
extern MockLittleFS LittleFS;
