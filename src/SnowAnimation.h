#ifndef _SNOW_ANIMATION_H
#define _SNOW_ANIMATION_H

#include <vector>
#include <TFT_eSPI.h>
#include "ChipSelect.h"

/*
 * A screen saver: snow falling on all six displays, different on each, settling into drifts at the
 * bottom. Only what moved is drawn again, straight onto the displays, one at a time. A full frame
 * for each display would be six 64.8 KB pushes, about 80 ms, for every frame.
 */
class SnowAnimation {
public:
	static const uint8_t DISPLAYS = 6;

	// displays: the digit of each display from the left, for ChipSelect
	void init(TFT_eSPI *tft, ChipSelect *chipSelect, const uint8_t displays[DISPLAYS]);

	// Whether a frame is due. After a break of more than a second it starts again, under a clear sky.
	bool loop();

	// Moves the snow on and draws what changed. bottom: how far down the snow can go on each display
	// from the left, less where a status is shown. Returns true if it drew everything again, which
	// clears the displays above bottom.
	bool animate(uint8_t brightness, const int16_t bottom[DISPLAYS]);

private:
	struct Flake {
		float x;			// Where it sways around
		float y;
		float speed;		// Pixels a frame
		float phase;		// Of the sway
		uint8_t r;			// Radius, 1-3: bigger ones are nearer, so brighter and faster
		bool drawn;
		int16_t drawnX, drawnY;
	};

	static const uint8_t FLAKES = 14;		// On each display
	static const uint8_t MAX_DRIFT = 36;	// Pixels of snow on the ground
	static const uint16_t FRAME_MS = 50;

	TFT_eSPI *tft = nullptr;
	ChipSelect *chipSelect = nullptr;
	uint8_t displays[DISPLAYS];
	int16_t width = 0, height = 0;

	Flake flakes[DISPLAYS][FLAKES];
	std::vector<uint8_t> drift[DISPLAYS];	// Height of the snow on the ground, for each column
	int16_t lastBottom[DISPLAYS];
	uint8_t lastBrightness = 0;
	unsigned long lastFrame = 0;
	bool restart = true;

	void newFlake(Flake &flake, bool anywhere);
	int16_t flakeX(const Flake &flake);
	uint16_t flakeColor(uint8_t r, uint8_t brightness);
	uint16_t driftColor(uint8_t brightness);
	void drawAll(uint8_t display, uint8_t brightness, int16_t bottom);
	void erase(uint8_t display, const Flake &flake, uint8_t brightness, int16_t bottom);
	void settle(uint8_t display, int16_t x, uint8_t r, uint8_t brightness, int16_t bottom);
};

#endif
