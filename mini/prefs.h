// A small stand-in for the ESP32's Preferences (NVS) on the ESP8266: each namespace is
// a JSON file on LittleFS (/<namespace>.json). Same calls as the ESP32 firmwares use,
// so the settings code reads the same. Written on end() when something changed.
#pragma once
#include <Arduino.h>
#include <LittleFS.h>

class Preferences {
 public:
  bool begin(const char *ns, bool readOnly = false) {
    path = String("/") + ns + ".json";
    ro = readOnly; dirty = false;
    doc.clear();
    if (!mounted) mount();
    File f = LittleFS.open(path, "r");
    if (f) { if (deserializeJson(doc, f)) doc.clear(); f.close(); }
    if (!doc.is<JsonObject>()) doc.to<JsonObject>();
    return true;
  }
  void end() {
    if (dirty && !ro && mounted) {
      File f = LittleFS.open(path, "w");
      if (f) { serializeJson(doc, f); f.close(); }
    }
    doc.clear(); dirty = false;
  }
  bool clear() {
    doc.to<JsonObject>();
    if (mounted) LittleFS.remove(path);
    dirty = false;
    return true;
  }
  bool isKey(const char *k) { return doc[k].is<JsonVariantConst>() && !doc[k].isNull(); }

  String  getString(const char *k, const String &d = String()) { return isKey(k) ? doc[k].as<String>() : d; }
  int32_t getInt(const char *k, int32_t d = 0)      { return isKey(k) ? doc[k].as<int32_t>() : d; }
  uint8_t getUChar(const char *k, uint8_t d = 0)    { return isKey(k) ? doc[k].as<uint8_t>() : d; }
  uint16_t getUShort(const char *k, uint16_t d = 0) { return isKey(k) ? doc[k].as<uint16_t>() : d; }
  bool    getBool(const char *k, bool d = false)    { return isKey(k) ? doc[k].as<bool>() : d; }

  void putString(const char *k, const String &v) { set(k, v); }
  void putInt(const char *k, int32_t v)      { set(k, v); }
  void putUChar(const char *k, uint8_t v)    { set(k, v); }
  void putUShort(const char *k, uint16_t v)  { set(k, v); }
  void putBool(const char *k, bool v)        { set(k, v); }

  // Erase every namespace (factory reset).
  static void eraseAll() { if (!mounted) mount(); LittleFS.format(); }

 private:
  template <typename T> void set(const char *k, const T &v) {
    if (ro) return;
    if (isKey(k) && doc[k].as<T>() == v) return;
    doc[k] = v; dirty = true;
  }
  static void mount() {
    if (!LittleFS.begin()) { LittleFS.format(); LittleFS.begin(); }   // first start: empty flash
    mounted = true;
  }
  static inline bool mounted = false;
  String path;
  bool ro = false, dirty = false;
  JsonDocument doc;
};
