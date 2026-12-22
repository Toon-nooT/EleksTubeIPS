#ifndef FACE_COLORS_H
#define FACE_COLORS_H

#include <Arduino.h>

/*
 * The colour chosen for each clock face on the Files page, see FaceColor.h. Kept in
 * /ips/face_colors.json as {"<face>":[hue,strength],...}, or [hue,strength,speed,readability] for a live
 * face that has those set, see LiveClock.h. Apart from the faces themselves, so the
 * uploaded archives stay as they were. A face without an entry is shown as it is. The web page reads
 * the file directly.
 *
 * Safe to call from any task.
 */
struct FaceLook {
  uint16_t hue = 0;
  uint8_t strength = 0;
  uint8_t speed = 100;        // Of a live face, in percent
  uint8_t readability = 0;    // And how much clearer than it is by itself, 0-100

  bool moves() const { return speed != 100 || readability != 0; }
};

namespace FaceColors {
  // As the face was uploaded, if nothing was chosen for it
  FaceLook get(const String &face);
  // A look that changes nothing removes the face's entry
  bool set(const String &face, const FaceLook &look);
}

#endif
