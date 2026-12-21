#ifndef FACE_COLORS_H
#define FACE_COLORS_H

#include <Arduino.h>

/*
 * The colour chosen for each clock face on the Files page, see FaceColor.h. Kept in
 * /ips/face_colors.json as {"<face>":[hue,strength],...}, apart from the faces themselves, so the
 * uploaded archives stay as they were. A face without an entry is shown as it is. The web page reads
 * the file directly.
 *
 * Safe to call from any task.
 */
namespace FaceColors {
  // hue and strength are 0 if the face has no colour
  void get(const String &face, uint16_t &hue, uint8_t &strength);
  // Hue 0 with strength 0 removes the face's entry
  bool set(const String &face, uint16_t hue, uint8_t strength);
}

#endif
