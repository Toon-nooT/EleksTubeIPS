#include "FaceColors.h"
#include "FaceColor.h"
#include <LittleFS.h>
#include <ArduinoJson.h>

#define FACE_COLORS_FILE "/ips/face_colors.json"
#define FACE_COLORS_TEMP "/ips/face_colors.tmp"

namespace FaceColors {
  // The web server's task writes, the clock task reads
  static SemaphoreHandle_t mutex = xSemaphoreCreateMutex();

  // Through a String rather than straight from the file: the clock already has ArduinoJson's code for
  // Strings, and the file is small
  static void load(JsonDocument &doc) {
    fs::File file = LittleFS.open(FACE_COLORS_FILE, "r");
    if (file) {
      String json = file.readString();
      file.close();
      if (deserializeJson(doc, json)) {
        doc.clear();
      }
    }
    if (!doc.is<JsonObject>()) {
      doc.to<JsonObject>();
    }
  }

  void get(const String &face, uint16_t &hue, uint8_t &strength) {
    xSemaphoreTake(mutex, portMAX_DELAY);
    JsonDocument doc;
    load(doc);
    JsonArray color = doc[face];
    hue = color[0] | 0;
    strength = color[1] | 0;
    xSemaphoreGive(mutex);
  }

  bool set(const String &face, uint16_t hue, uint8_t strength) {
    hue %= 360;
    if (strength > 100) {
      strength = 100;
    }

    xSemaphoreTake(mutex, portMAX_DELAY);
    JsonDocument doc;
    load(doc);
    if (!FaceColor::changes(hue, strength) && !doc[face].is<JsonArray>()) {
      xSemaphoreGive(mutex);
      return true;  // Nothing to take away
    }

    if (FaceColor::changes(hue, strength)) {
      JsonArray color = doc[face].to<JsonArray>();
      color.add(hue);
      color.add(strength);
    } else {
      doc.remove(face);
    }

    bool ok;
    if (doc.size() == 0) {
      ok = !LittleFS.exists(FACE_COLORS_FILE) || LittleFS.remove(FACE_COLORS_FILE);
    } else {
      // Written next to it and then swapped, so a power cut leaves either the old file or the new one
      String json;
      serializeJson(doc, json);
      fs::File file = LittleFS.open(FACE_COLORS_TEMP, "w");
      ok = file && file.print(json) == json.length();
      if (file) {
        file.close();
      }
      if (ok && !LittleFS.rename(FACE_COLORS_TEMP, FACE_COLORS_FILE)) {
        // LittleFS replaces the old file, but don't count on every file system doing that
        LittleFS.remove(FACE_COLORS_FILE);
        ok = LittleFS.rename(FACE_COLORS_TEMP, FACE_COLORS_FILE);
      }
      if (!ok) {
        LittleFS.remove(FACE_COLORS_TEMP);
      }
    }
    xSemaphoreGive(mutex);

    return ok;
  }
}
