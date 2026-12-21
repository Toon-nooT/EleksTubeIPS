#ifndef _AURORA_CLOCK_H
#define _AURORA_CLOCK_H

#include <stdint.h>
#include <stddef.h>

/*
 * Draws the clock's digits live, as northern lights: on each display particles run along the strokes of
 * its digit and light up the sky around them, with rays rising from them in curtains that wave across
 * all six displays. When a digit changes its particles fly to the new one.
 *
 * The light is kept in a grid of 3 x 3 pixel cells for each display, that fades a little every frame.
 * It's shown smoothed, and only where it changed: a full picture for each display would be six 64.8 KB
 * pushes, about 80 ms, for every frame.
 *
 * No Arduino or display code in here, so the simulator runs this same file, see sim/live in the fork's
 * repository. Whole numbers only.
 */
class AuroraClock {
public:
	static const uint8_t DISPLAYS = 6;
	static const int16_t WIDTH = 135, HEIGHT = 240;
	static const uint8_t FRAME_MS = 40;

	// For the light of all displays: what it is, and what the displays show of it
	static const int16_t CELL = 3, COLUMNS = WIDTH / CELL, ROWS = HEIGHT / CELL;
	static const size_t BUFFER_SIZE = 2 * DISPLAYS * COLUMNS * ROWS;

	// Draws w x h pixels at x, y on the display being rendered. They're ready to send: high byte first.
	typedef void (*Push)(void *context, int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *pixels);

	void begin(uint8_t *buffer, uint32_t seed);

	// Something else used the buffer: the light starts from dark, but the particles are where they were
	void bufferLost();

	// What a display shows, by its number from the left: '0' to '9', ':', 'a' for AM, 'p' for PM, ' ', or
	// NONE for a display that something else draws on
	static const char NONE = 0;
	void setGlyph(uint8_t display, char glyph);
	char getGlyph(uint8_t display) const { return glyphs[display]; }

	// Draw all of a display again at the next render()
	void redraw(uint8_t display) { stale[display] = true; }

	// The colours from dark to bright, as RGB565. Change them between these two if need be.
	static const uint16_t COLORS = 256;
	uint16_t* resetColors();
	void useColors();

	// Moves everything on by one frame
	void step();

	// Shows what changed on a display, above bottom
	void render(uint8_t display, int16_t bottom, Push push, void *context);

private:
	static const uint8_t PARTICLES = 170;	// On each display
	static const uint8_t WANDERERS = 14;	// Blown past all of the displays
	static const uint8_t UNIT = 32;			// Positions are in 1/32 pixel
	static const uint8_t MORPH_FRAMES = 14;

	struct Particle {
		int16_t x, y;
		int16_t vx, vy;
		uint16_t at;		// How far along the strokes it is
		uint8_t phase;
		uint8_t pace;
	};
	struct Wanderer {
		int32_t x;			// From the left of the first display
		int16_t y;
		uint8_t phase, speed;
	};

	Particle particles[DISPLAYS][PARTICLES];
	Wanderer wanderers[WANDERERS];
	char glyphs[DISPLAYS] = {};
	char shapes[DISPLAYS] = {};	// Where the particles are: a colon that blinks stays one, but dims
	uint8_t morph[DISPLAYS] = {};
	bool stale[DISPLAYS] = {};
	uint8_t *light = nullptr;	// [display][row][column]
	uint8_t *shown = nullptr;	// The same, as it was last drawn
	uint16_t colors[COLORS];
	uint16_t frame = 0;
	uint32_t seed = 1;

	uint32_t random(uint32_t below);
	static int16_t wave(uint8_t angle);
	uint8_t curtain(int32_t x) const;
	void add(uint8_t *grid, int16_t x, int16_t y, uint8_t amount);
	void drawSky(uint8_t display);
	void moveParticles(uint8_t display);
	void newWanderer(Wanderer &w, bool anywhere);
};

#endif
