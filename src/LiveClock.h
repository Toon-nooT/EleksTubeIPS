#ifndef _LIVE_CLOCK_H
#define _LIVE_CLOCK_H

#include <stdint.h>
#include <stddef.h>

/*
 * Draws the clock's digits live, out of light: on each display particles run along the strokes of its digit
 * and light up what's around them. When a digit changes its particles go to the new one. What the light
 * looks like, how it moves and what else there is to see is the style: northern lights, fire, stars...
 *
 * The light is kept in a grid of 3 x 3 pixel cells for each display, that fades a little every frame.
 * It's shown smoothed, and only where it changed: a full picture for each display would be six 64.8 KB
 * pushes, about 80 ms, for every frame.
 *
 * Two kinds of style do something else. In the liquids, mercury, goo and ferro, the grid holds how much liquid there
 * is: the particles are blobs of it that melt together, and it's drawn with the light falling on its surface.
 * It drips into a pool whose waves go on from display to display. And flip draws the cards of a split-flap
 * clock, pixel by pixel, as they fall.
 *
 * And in code, console and supercomputer there's no digit drawn at all. The display is full of falling characters, or of a
 * control panel's lamps, that go on and off by chance. Where the digit is that chance is higher: look
 * through your eyelashes, or from afar, and there it is.
 *
 * Balloon has no grid either: each display is a balloon with the digit printed on it, worked out row by row,
 * and only the rows and pixels where it is or was are sent.
 *
 * Nixie keeps how far each spot is from the digit's wire, which says how much of its glow there is, and at the
 * corners of large tiles how brightly the wire burns and how much light of the whole digit falls there. The
 * latter lights the glass and metal of the tube, see LiveTube.h. That changes slowly, and a tile is only sent if
 * it did.
 *
 * What's from TERMINAL on is in LiveScenes.cpp: small scenes that paint every row anew. Only the stretches that
 * differ from last time are sent.
 *
 * No Arduino or display code in here, so the simulator runs this same file, see sim/live in the fork's
 * repository. Whole numbers only.
 */
class LiveClock {
public:
	enum Style { AURORA, FIRE, STARS, RAIN, LIGHTNING, SAND, LAVA, MERCURY, GOO, FLIP, CODE, CONSOLE, FERRO, SUPERCOMPUTER, BALLOON, NIXIE, NIXIE_BARE,
		// These are in LiveScenes.cpp
		TERMINAL, SANDGLASS, SHOAL, BLACKHOLE, CAT, ZEN, PINART, BLOCKFALL, PAINT, SKYLINE, JELLY, UFO,
		STYLES };

	// The style with this name, as in a face's live.txt. STYLES if there's none.
	static Style styleOf(const char *name);

	static const uint8_t DISPLAYS = 6;
	static const int16_t WIDTH = 135, HEIGHT = 240;
	static const uint8_t FRAME_MS = 40;

	// For the light of all displays: what it is, what the displays show of it, and where the digits are
	static const int16_t CELL = 3, COLUMNS = WIDTH / CELL, ROWS = HEIGHT / CELL;
	static const size_t BUFFER_SIZE = 3 * DISPLAYS * COLUMNS * ROWS;

	// Draws w x h pixels at x, y on the display being rendered. They're ready to send: high byte first.
	typedef void (*Push)(void *context, int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *pixels);

	void begin(Style style, uint8_t *buffer, uint32_t seed);

	// The points along the strokes of a glyph, in pixels. Nothing for a space.
	static const uint8_t POINTS = 96;
	static const uint8_t (*pointsOf(char glyph))[2];

	// Shows hours up to 24, whatever the clock is set to
	static bool isFor24Hours(Style style) { return style == TERMINAL; }

	// How fast everything moves, 25 to 200 percent. A digit takes no longer to change when that's slow.
	static const uint8_t SLOWEST = 25, FASTEST = 200;
	void setSpeed(uint8_t percent) { speed = percent < SLOWEST ? SLOWEST : percent > FASTEST ? FASTEST : percent; }

	// How much easier the digits are to read than the style has them, 0 to 100: they're filled in, and what's
	// around them is dimmed
	void setClarity(uint8_t percent) { clarity = percent > 100 ? 100 : percent; }

	// Something else used the buffer: the light starts from dark, but the particles are where they were
	void bufferLost();

	// What a display shows, by its number from the left: '0' to '9', ':', 'a' for AM, 'p' for PM, ' ', or
	// NONE for a display that something else draws on
	static const char NONE = 0;
	void setGlyph(uint8_t display, char glyph);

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
	static const uint8_t MOTES = 60;		// Things that move behind the digits, past all displays
	static const uint8_t UNIT = 32;			// Positions are in 1/32 pixel
	static const uint8_t MORPH_FRAMES = 14;
	static const uint8_t FLIP_FRAMES = 11;

	struct Particle {
		int16_t x, y;
		int16_t vx, vy;
		uint16_t at;		// How far along the strokes it is
		uint8_t phase;
		uint8_t pace;
	};
	struct Mote {
		int16_t x;			// From the left of the first display
		int16_t y;
		uint8_t phase, speed;
		int16_t to;			// Where a drop that rises ends
	};

	Style style = AURORA;
	Particle particles[DISPLAYS][PARTICLES];
	Mote motes[MOTES];
	char glyphs[DISPLAYS] = {};
	char shapes[DISPLAYS] = {};	// Where the particles are: a colon that blinks stays one, but dims
	uint8_t morph[DISPLAYS] = {};
	bool stale[DISPLAYS] = {};
	uint8_t *light = nullptr;	// [display][row][column]
	uint8_t *shown = nullptr;	// The same, as it was last drawn
	uint16_t colors[COLORS];
	uint16_t frame = 0;
	int16_t surface[DISPLAYS * COLUMNS] = {};	// Of the pool: how far above its level, and how fast it rises
	int16_t rising[DISPLAYS * COLUMNS] = {};
	char flipFrom[DISPLAYS] = {};	// The card that falls, over the one of glyphs[]
	uint8_t flip[DISPLAYS] = {};	// How far it is: 0 when it starts, FLIP_FRAMES when it's down
	uint8_t flipDrawn[DISPLAYS] = {};
	bool masked[DISPLAYS] = {};		// The buffer has which tiles are in the digit
	uint32_t seed = 1;
	uint8_t speed = 100, clarity = 0;
	uint8_t due = 0;				// Of the next step, in percent
	uint8_t eased[DISPLAYS] = {};	// How much of the last step a display shows, and how much it has to
	uint8_t ease[DISPLAYS] = {};

	uint8_t* lightOf(uint8_t display) { return light + (size_t)display * COLUMNS * ROWS; }
	uint8_t* nearOf(uint8_t display) { return light + (size_t)(2 * DISPLAYS + display) * COLUMNS * ROWS; }
	void advance(uint8_t displays, bool everything);
	void findNear(uint8_t display);
	uint8_t clearer(uint8_t display, uint8_t v, uint8_t near, bool pool) const;
	uint32_t random(uint32_t below);
	static int16_t wave(uint8_t angle);
	uint8_t curtain(int32_t x) const;

	void add(uint8_t *grid, int16_t x, int16_t y, uint8_t amount);
	void addAround(uint8_t *grid, int16_t x, int16_t y, uint8_t amount);
	void addPast(int16_t x, int16_t y, uint8_t amount);

	__attribute__((noinline)) void renderGrid(uint8_t display, int16_t bottom, Push push, void *context);
	void fade(uint8_t display);
	void burn(uint8_t display);
	void drawSky(uint8_t display);
	void drawBolts(uint8_t display);
	void drawDune(uint8_t display);
	void drawBubbles(uint8_t display);
	void moveParticles(uint8_t display);
	bool isLiquid() const { return style == MERCURY || style == GOO || style == FERRO; }
	void moveSurface();
	void drawPool(uint8_t display);
	void addBlob(uint8_t *grid, int16_t x, int16_t y, uint8_t much = 13);
	void addSpike(uint8_t *grid, int16_t x, int16_t y, uint8_t much);
	void moveDrops(uint8_t displays, bool move);
	void flipRow(uint8_t display, int16_t y, uint16_t *pixels);
	void renderFlip(uint8_t display, int16_t bottom, Push push, void *context);

	// The displays of small tiles. In the light of a display: how bright each is, whether it's in the digit
	// and which character it has.
	struct Tiles {
		uint8_t width, height, columns, rows, left;
		uint8_t shift;		// Of every other row, to the right

		int16_t x(uint8_t column, uint8_t row) const { return left + column * width + (row & 1 ? shift : 0); }
	};
	static const Tiles codeTiles, consoleTiles, blinkerTiles;
	static const uint16_t MOST_TILES = COLUMNS * ROWS / 3;
	bool isTiled() const { return style == CODE || style == CONSOLE || style == SUPERCOMPUTER; }
	const Tiles& tilesOf() const { return style == CODE ? codeTiles : style == CONSOLE ? consoleTiles : blinkerTiles; }
	void maskTiles(uint8_t display);
	void stepCode(uint8_t display);
	void stepConsole(uint8_t display);
	void stepBlinkers(uint8_t display);
	void drawBlinker(uint8_t display, uint8_t column, uint8_t row, uint8_t state, uint16_t *pixels);
	void drawCharacter(uint8_t state, uint16_t *pixels);
	void drawLamp(uint8_t display, uint8_t column, uint8_t row, uint8_t state, uint16_t *pixels);
	void renderTiles(uint8_t display, int16_t bottom, Push push, void *context);

	// A balloon, in 1/8 pixel: where its middle is, and how far each row leans for every 256 rows down
	struct Balloon {
		int16_t x, y, lean;
	};
	static const uint8_t POP_FRAMES = 17, POP_ENDS = 7, POP_ENTERS = 3;		// The next one comes while the shreds fall
	uint8_t hues[DISPLAYS] = {};	// Its colour, that of the one before, and from where it came
	uint8_t hueFrom[DISPLAYS] = {};
	uint8_t cameFrom[DISPLAYS] = {};
	void setBalloonColors();
	Balloon balloonOf(uint8_t display, bool popped) const;
	void balloonRow(uint8_t display, int16_t y, uint16_t *pixels, uint8_t &from, uint8_t &to);
	void renderBalloon(uint8_t display, int16_t bottom, Push push, void *context);
	uint16_t blend(uint16_t a, uint16_t b, uint8_t eighths) const;
	void fillRun(uint16_t *pixels, int16_t from, int16_t to, uint16_t color, uint8_t &first, uint8_t &last) const;

	// The nixie tubes: cells of 2 x 2 pixels, tiles of 15 x 16
	static const int16_t WIRE_COLUMNS = 68, WIRE_ROWS = 120, WIRE_CELLS = WIRE_COLUMNS * WIRE_ROWS;
	static const uint8_t TILE_WIDE = 15, TILE_HIGH = 16, CORNERS = 10 * 16;
	static const uint8_t NIXIE_OUT = 4, NIXIE_FRAMES = 14;	// The old digit fades, then the new one comes on
	uint8_t burns[DISPLAYS] = {};		// How brightly a digit is on
	uint8_t glow[256] = {};			// By how far from the wire, in 1/4 pixel
	uint8_t reach[232] = {};		// How much light gets how far
	int16_t bent[WIDTH] = {};		// What's seen by reflection in the sides of the glass
	uint8_t* wireOf(uint8_t display) { return light + (size_t)display * WIRE_CELLS; }
	uint8_t* unlitOf(uint8_t display) { return light + (size_t)DISPLAYS * WIRE_CELLS + (size_t)display * WIRE_CELLS / 4; }
	uint8_t* cornersOf(uint8_t display) { return light + (size_t)DISPLAYS * WIRE_CELLS * 5 / 4 + (size_t)display * CORNERS; }
	uint8_t* fallsOf(uint8_t display) { return cornersOf(DISPLAYS) + (size_t)display * CORNERS; }
	bool isNixie() const { return style == NIXIE || style == NIXIE_BARE; }
	int16_t wireX(uint8_t x) const;		// Of a point of a digit, in 1/4 pixel: without the glass there's room for more
	int16_t wireY(uint8_t y) const;
	void beginNixie();
	void setNixieColors();
	uint8_t falling(uint8_t display, uint8_t column, uint8_t row) const;
	void bendWire(uint8_t display, char glyph);
	uint8_t burning(uint8_t display, uint8_t column, uint8_t row) const;
	void renderNixie(uint8_t display, int16_t bottom, Push push, void *context);

	// The scenes
	struct Canvas;
	uint8_t ages[DISPLAYS] = {};	// Frames since the digit changed, up to 255
	uint16_t since[DISPLAYS] = {};	// And how many there were between the last changes
	uint16_t lives[DISPLAYS] = {};
	bool isScene() const { return style >= TERMINAL; }
	void* scratch() { return particles; }
	void setSceneColors();
	void beginScene();
	void changeScene(uint8_t display);
	void stepScene(uint8_t displays, bool everything);
	void renderScene(uint8_t display, int16_t bottom, Push push, void *context);
	void stepTerminal();
	void stepShoal(uint8_t display);
	void stepPins(uint8_t display);
	void stepSkyline(uint8_t display);
	void drawTerminal(Canvas &canvas);
	void drawSandglass(Canvas &canvas);
	void drawShoal(Canvas &canvas);
	void drawBlackhole(Canvas &canvas);
	void drawCat(Canvas &canvas);
	void drawZen(Canvas &canvas);
	void drawPins(Canvas &canvas);
	void drawBlocks(Canvas &canvas);
	void drawPaint(Canvas &canvas);
	void drawSkyline(Canvas &canvas);
	void drawJelly(Canvas &canvas);
	void drawUfo(Canvas &canvas);
	void newMote(Mote &mote, bool anywhere);
	void moveMotes();
};

#endif
