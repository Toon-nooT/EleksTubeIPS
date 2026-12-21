#ifndef FACE_COLOR_H
#define FACE_COLOR_H

#include <stdint.h>

/*
 * Recolours a clock face as it is drawn, so the face's archive stays as it was uploaded.
 *
 * Two settings, kept per face (see FaceColors.h):
 *   hue       0-359 degrees. Turns every colour around the colour wheel by that much.
 *   strength  0-100. Mixes each pixel towards the colour at 'hue' degrees, at the pixel's own
 *             brightness. That colours a white or grey face, and keeps its light and dark.
 * Black stays black, and hue 0 with strength 0 leaves the face exactly as it is.
 *
 * Whole numbers only, in this order, so that web/src/facecolor.js, which shows the preview on the
 * Files page, gets the same pixels. Change both or neither.
 */
namespace FaceColor {
  // Hues go from 0 to 1535: six sectors of 256 between red, yellow, green, cyan, blue and magenta
  static const int32_t HUES = 1536;

  inline int32_t shiftOf(int32_t hueDegrees) {
    return (hueDegrees % 360) * HUES / 360;
  }

  inline bool changes(int32_t hueDegrees, int32_t strength) {
    return (hueDegrees % 360) != 0 || strength != 0;
  }

  // h 0-1535, s and v 0-255
  inline void hsvToRgb(int32_t h, int32_t s, int32_t v, int32_t &r, int32_t &g, int32_t &b) {
    int32_t f = h & 0xff;
    int32_t p = v * (255 - s) / 255;
    int32_t q = v * (255 - s * f / 255) / 255;
    int32_t t = v * (255 - s * (255 - f) / 255) / 255;

    switch (h >> 8) {
      case 0: r = v; g = t; b = p; break;
      case 1: r = q; g = v; b = p; break;
      case 2: r = p; g = v; b = t; break;
      case 3: r = p; g = q; b = v; break;
      case 4: r = t; g = p; b = v; break;
      default: r = v; g = p; b = q; break;
    }
  }

  // r5, g6 and b5 are the parts of an RGB565 pixel, as the BMP decoder has them. shift is from shiftOf().
  inline void apply(uint16_t &r5, uint16_t &g6, uint16_t &b5, int32_t shift, int32_t strength) {
    int32_t r = (r5 << 3) | (r5 >> 2);
    int32_t g = (g6 << 2) | (g6 >> 4);
    int32_t b = (b5 << 3) | (b5 >> 2);

    int32_t max = r > g ? (r > b ? r : b) : (g > b ? g : b);
    if (max == 0) {
      return;
    }
    int32_t min = r < g ? (r < b ? r : b) : (g < b ? g : b);
    int32_t delta = max - min;

    if (shift != 0 && delta != 0) {
      int32_t h;
      if (max == r) {
        h = (g - b) * 256 / delta;
        if (h < 0) {
          h += HUES;
        }
      } else if (max == g) {
        h = 512 + (b - r) * 256 / delta;
      } else {
        h = 1024 + (r - g) * 256 / delta;
      }
      h = (h + shift) % HUES;
      hsvToRgb(h, delta * 255 / max, max, r, g, b);
    }

    if (strength != 0) {
      int32_t cr, cg, cb;
      hsvToRgb(shift, 255, max, cr, cg, cb);
      r += (cr - r) * strength / 100;
      g += (cg - g) * strength / 100;
      b += (cb - b) * strength / 100;
    }

    r5 = r >> 3;
    g6 = g >> 2;
    b5 = b >> 3;
  }

  // A BMP palette entry, 0x00RRGGBB, the way the decoder reads it: the top 5, 6 and 5 bits
  inline uint32_t applyToPaletteEntry(uint32_t c, int32_t shift, int32_t strength) {
    uint16_t b = (c >> 3) & 0x1f, g = (c >> 10) & 0x3f, r = (c >> 19) & 0x1f;
    apply(r, g, b, shift, strength);
    return ((uint32_t)r << 19) | ((uint32_t)g << 10) | ((uint32_t)b << 3);
  }
}

#endif
