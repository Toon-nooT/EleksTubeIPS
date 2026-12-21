#include "SnowAnimation.h"

void SnowAnimation::init(TFT_eSPI *tft, ChipSelect *chipSelect, const uint8_t displays[DISPLAYS]) {
	this->tft = tft;
	this->chipSelect = chipSelect;
	width = tft->width();
	height = tft->height();
	for (uint8_t d = 0; d < DISPLAYS; d++) {
		this->displays[d] = displays[d];
		drift[d].assign(width, 0);
	}
}

bool SnowAnimation::loop() {
	unsigned long now = millis();
	if (now - lastFrame < FRAME_MS) {
		return false;
	}
	if (now - lastFrame > 1000) {
		restart = true;
	}
	lastFrame = now;
	return true;
}

// Above the displays, a little way up so they don't all come in at once, or anywhere for a new sky
void SnowAnimation::newFlake(Flake &flake, bool anywhere) {
	flake.r = 1 + random(3);
	flake.x = flake.r + random(width - 2 * flake.r);
	flake.y = anywhere ? random(height) : -flake.r - random(height / 3);
	flake.speed = 0.3f + flake.r * 0.35f + random(30) / 100.0f;
	flake.phase = random(628) / 100.0f;
	flake.drawn = false;
}

int16_t SnowAnimation::flakeX(const Flake &flake) {
	int16_t x = flake.x + sinf(flake.phase) * (2 + flake.r);
	return constrain(x, flake.r, width - 1 - flake.r);
}

uint16_t SnowAnimation::flakeColor(uint8_t r, uint8_t brightness) {
	uint16_t v = (130 + r * 40) * brightness / 255;	// Nearer is brighter
	return tft->color565(v * 7 / 8, v * 15 / 16, v);	// A little blue
}

uint16_t SnowAnimation::driftColor(uint8_t brightness) {
	uint16_t v = 210 * brightness / 255;
	return tft->color565(v * 7 / 8, v * 15 / 16, v);
}

// Clears the display above bottom and draws the drift and the flakes on it
void SnowAnimation::drawAll(uint8_t d, uint8_t brightness, int16_t bottom) {
	tft->fillRect(0, 0, width, bottom, TFT_BLACK);
	uint16_t color = driftColor(brightness);
	for (int16_t x = 0; x < width; x++) {
		if (drift[d][x] > 0) {
			tft->drawFastVLine(x, bottom - drift[d][x], drift[d][x], color);
		}
	}
	for (Flake &flake : flakes[d]) {
		flake.drawn = false;
	}
}

// Removes a flake where it was drawn, and draws again any drift that was under it
void SnowAnimation::erase(uint8_t d, const Flake &flake, uint8_t brightness, int16_t bottom) {
	int16_t x0 = flake.drawnX - flake.r, y0 = flake.drawnY - flake.r;
	int16_t size = 2 * flake.r + 1;
	tft->fillRect(x0, y0, size, size, TFT_BLACK);

	uint16_t color = driftColor(brightness);
	for (int16_t x = max<int16_t>(x0, 0); x < x0 + size && x < width; x++) {
		int16_t top = bottom - drift[d][x];
		if (y0 + size > top && drift[d][x] > 0) {
			int16_t from = max(top, y0);
			tft->drawFastVLine(x, from, min<int16_t>(y0 + size, bottom) - from, color);
		}
	}
}

// A flake landed at x: the drift under it grows, most in the middle. Snow slides off a step of two
// pixels or more, so the drifts come out as smooth mounds rather than spikes.
void SnowAnimation::settle(uint8_t d, int16_t x, uint8_t r, uint8_t brightness, int16_t bottom) {
	std::vector<uint8_t> &h = drift[d];
	uint16_t color = driftColor(brightness);
	for (int16_t c = x - r; c <= x + r; c++) {
		if (c < 0 || c >= width || (c != x && random(2))) {
			continue;
		}
		int16_t at = c;
		for (uint8_t n = 0; n < 16; n++) {
			int16_t left = at > 0 ? at - 1 : at, right = at < width - 1 ? at + 1 : at;
			int16_t lower = h[left] < h[right] || (h[left] == h[right] && random(2)) ? left : right;
			if (h[at] < h[lower] + 2) {
				break;
			}
			at = lower;
		}
		if (h[at] < MAX_DRIFT) {
			h[at]++;
			tft->drawPixel(at, bottom - h[at], color);
		}
	}
}

bool SnowAnimation::animate(uint8_t brightness, const int16_t bottom[DISPLAYS]) {
	bool all = restart || brightness != lastBrightness;
	bool redrew = false;
	if (restart) {
		for (uint8_t d = 0; d < DISPLAYS; d++) {
			drift[d].assign(width, 0);
			for (Flake &flake : flakes[d]) {
				newFlake(flake, true);
			}
		}
		restart = false;
	}
	lastBrightness = brightness;

	for (uint8_t d = 0; d < DISPLAYS; d++) {
		chipSelect->setDigit(displays[d]);

		if (all || bottom[d] != lastBottom[d]) {
			lastBottom[d] = bottom[d];
			drawAll(d, brightness, bottom[d]);
			redrew = true;
		}

		for (Flake &flake : flakes[d]) {
			flake.y += flake.speed;
			flake.phase += 0.08f;
			int16_t x = flakeX(flake);
			int16_t y = flake.y;

			if (y + flake.r >= bottom[d] - drift[d][x]) {
				if (flake.drawn) {
					erase(d, flake, brightness, bottom[d]);
				}
				settle(d, x, flake.r, brightness, bottom[d]);
				newFlake(flake, false);
				continue;
			}

			if (flake.drawn && x == flake.drawnX && y == flake.drawnY) {
				continue;
			}
			if (flake.drawn) {
				erase(d, flake, brightness, bottom[d]);
			}
			flake.drawn = false;
			if (y - flake.r >= 0) {		// Coming in from above: not until it's all there
				tft->fillCircle(x, y, flake.r, flakeColor(flake.r, brightness));
				flake.drawn = true;
				flake.drawnX = x;
				flake.drawnY = y;
			}
		}
	}

	return redrew;
}
