#ifndef TFTS_H
#define TFTS_H

// Call up the LittleFS FLASH filing system this is part of the ESP Core
#define FS_NO_GLOBALS
#include <FS.h>
#include <TFT_eSPI.h>
#include "ChipSelect.h"
#include "DigitalRainAnimation.h"
#include "SnowAnimation.h"
#include "LiveClock.h"

#define TFT_PWM_CHANNEL 0
#define TFT_PWM_FREQ 20000   // PWM frequency for TFT dimming (Hz)
#define TFT_PWM_RESOLUTION 8 // PWM resolution for TFT dimming (bits)

class StaticSprite : public TFT_eSprite {
public:
  StaticSprite(TFT_eSPI *tft) : TFT_eSprite(tft) {}
  void pushImageWithTransparency(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data, uint16_t transparentColor = 0);
  void pushImageWithAlpha(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data, uint8_t *alpha, uint8_t opaque);
  void init();

  #ifdef PSRAM_SPRITE
  static uint8_t *output_buffer;
  #else
  static uint8_t output_buffer[(TFT_HEIGHT * TFT_WIDTH + 1) * sizeof(uint16_t)];
  #endif
};

struct MaskData {
  uint16_t rMask = 0xf800;
  uint16_t gMask = 0x07e0;
  uint16_t bMask = 0x001f;
  uint16_t aMask = 0;
  uint8_t rShift = 11;
  uint8_t gShift = 5;
  uint8_t bShift = 0;
  uint8_t aShift = 0;
};

class TFTs : public TFT_eSPI {
public:
  TFTs() : TFT_eSPI(), chip_select(), enabled(false)
    {}

  // no == Do not send to TFT. yes == Send to TFT if changed. force == Send to TFT.
  enum show_t { no, yes, force };
  enum image_justification_t { TOP_LEFT, TOP_CENTER, TOP_RIGHT, MIDDLE_LEFT, MIDDLE_CENTER, MIDDLE_RIGHT, BOTTOM_LEFT, BOTTOM_CENTER, BOTTOM_RIGHT };
#ifdef TFTS_FX
  enum GRAPHICS_FX {
    NONE = 0,
    GREYSCALE,
    TINT
  };

  static ByteConfigItem& getFx() { static ByteConfigItem fx("fx", TINT); return fx; }
#endif
  static const char* INVALID_DIGIT;

  void claim();
  void release();

  void begin(fs::FS& fs);
  void clear();
  void setShowDigits(byte);

  void setDigit(uint8_t digit, const char* name, show_t show=yes);
  const char* getDigitName(uint8_t index) { return icons[index]; }

  void invalidateAllDigits();

  void showAllDigits() { for (uint8_t digit=0; digit < NUM_DIGITS; digit++) showDigit(digit); }
  void showDigit(uint8_t digit);
  TFT_eSprite& drawImage(uint8_t digit);
  StaticSprite& getSprite();

  void animateRain();
  void animateSnow();

  // A live clock face draws its digits itself, moving all the time, instead of from images. It's one if
  // its .tar.gz has a live.txt with the name of a LiveClock style, see checkLiveFace(). Any other name is
  // for a face with images.
  void setLiveFace(const String &name);
  bool isLiveFace()                  { return live != NULL; }
  // One that shows hours up to 24, whatever the setting is
  bool isLiveFor24Hours();
  // How fast that goes, for the Info page: empty without a live face
  const String& getLiveSpeed()       { return liveSpeed; }
  // Draws its next frame, if one is due. Call it often.
  void animateLiveFace();

  void setImageJustification(image_justification_t value) { imageJustification = value; }
  void setBox(uint16_t w, uint16_t h) { boxWidth = w; boxHeight = h; }
  // Controls the power to all displays
  void enableAllDisplays();
  void disableAllDisplays();
  void toggleAllDisplays()           { if (enabled) disableAllDisplays(); else enableAllDisplays(); }
  bool isEnabled()                   { return enabled; }
  void setDimming(uint8_t dimming);

  // A new picture on all displays (another mode, face, icon pack or slide set) can fade through black.
  // It dims the backlight, so only on builds that dim with it (DIM_WITH_TFT_BACKLIGHT_PIN). Any task
  // can request it; the clock task fades out before it draws, and in again once it has drawn.
  void setFadeTime(uint16_t ms)      { fadeMs = ms; }   // Each way, 0 = off
  void requestFade()                 { if (fadeMs > 0) fadeRequested = true; }
  void fadeOut();
  void fadeIn();

  // Making chip_select public so we don't have to proxy all methods, and the caller can just use it directly.
  ChipSelect chip_select;

  void setStatus(const char*);
  void setStatus(const String& s) { setStatus(s.c_str()); }
  // A small label above a value in bigger text. The value can have line breaks, or if split, a value
  // too long for one line can go on more.
  void setStatus(const char *label, const char *value, bool split = false);
  // A different one of those on each of the first count displays from the left, so all of them can be read
  // at once. The displays after them show as they are.
  struct DisplayStatus { const char *label; const char *value; bool split; };
  void setStatus(const DisplayStatus *statuses, uint8_t count);
  bool checkStatus();
  bool hasStatus() { return statusSet; }  // Until checkStatus() finds it has run out
  void printlnAll(const char* s);
  void printAll(const char* s);
  void drawMeter(int val, bool first, const char *legend);

  uint16_t dimColor(uint16_t pixel);
  void setMonochromeColor(int color);
  // Recolours the clock face's digits, not weather icons or slides, see FaceColor.h. True if that changed
  // anything, so the digits need drawing again.
  bool setFaceColor(uint16_t hue, uint8_t strength);
  // How fast a live face moves and how much clearer it is, in percent, see LiveClock.h
  void setLiveLook(uint8_t speed, uint8_t readability);

private:
  bool hasStatusOn(uint8_t digit);
  volatile bool fadeRequested = false;
  bool fadedOut = false;    // The backlight is off for a fade: fadeIn() turns it on again
  uint16_t fadeMs = 0;
  void rampBacklight(bool up);
  LiveClock *live = NULL;       // Only while a live face is in use: it's 14 KB
  bool liveBufferUsed = false;    // By something else than the live face
  bool liveRecolor = false;
  uint8_t liveSpeedPercent = 100;
  uint8_t liveReadability = 0;
  uint8_t liveDimming = 0;
  int16_t liveBottom[NUM_DIGITS];
  unsigned long liveFrame = 0;
  LiveClock::Style liveStyle = LiveClock::STYLES;
  uint32_t liveMicros = 0;        // What drawing one display takes, on average
  uint16_t liveFrames = 0, liveDrawn = 0;    // Since liveSince
  unsigned long liveSince = 0;
  String liveSpeed;
  bool showLiveDigit(uint8_t digit);
  static void pushLive(void *tfts, int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *pixels);

  static SemaphoreHandle_t tftMutex;

  TFT_eSprite& getStatusSprite(int16_t height);
  void showStatus(unsigned long duration);
#ifdef SMOOTH_FONT
  DigitalRainAnim& getMatrixAnimator();
#else
  DigitalRainAnimation& getMatrixAnimator();
#endif
  void drawStatus(uint8_t digit);
  void drawStatusEverywhere();
  void pushRain(TFT_eSprite &sprite);

  byte showDigits = 0;
  image_justification_t imageJustification = MIDDLE_CENTER;
  uint16_t boxWidth = TFT_WIDTH;
  uint16_t boxHeight = TFT_HEIGHT;
  uint8_t dimming = 255; // amount of dimming graphics
  int monochromeColor = -1;
  int32_t faceColorShift = 0;
  uint8_t faceColorStrength = 0;
  bool faceColorSet = false;
  bool recolor = false;  // While drawImage() draws a digit of the clock face

  unsigned long statusTime = 0;
  unsigned long statusDuration = 5000;
  bool statusSet = false;
  bool statusShrunk = false;
  // Copies of the statuses from setStatus(statuses, count), 0 of them when one status is on every display
  struct StatusText { char label[24]; char value[64]; bool split; };
  StatusText statusTexts[NUM_DIGITS];
  uint8_t statusCount = 0;

  uint16_t defaultTextColor = TFT_WHITE;
  uint16_t defaultTextBackground = TFT_BLACK;
  uint8_t current_graphic = 1;
  char icons[NUM_DIGITS][16];

  bool enabled;
  fs::FS* fs;

  bool LoadImageIntoBuffer(const char* filename);
  bool LoadBMPImageIntoBuffer(fs::File &file);
  bool LoadCLKImageIntoBuffer(fs::File &file);
  bool LoadImageBytesIntoSprite(int16_t w, int16_t h, uint8_t bpp, int16_t rowSize, bool reversed, MaskData *pMaskData, uint32_t *palette, fs::File &file);

  uint16_t read16(fs::File &f);
  uint32_t read32(fs::File &f);

  uint8_t FileInBuffer=255; // invalid, always load first image
  uint8_t NextFileRequired = 0; 
};

extern TFTs *tfts;


#endif // TFTS_H
