#include "LiveClock.h"
#include "LiveGlyphs.h"
#include "LiveCards.h"
#include "LiveTube.h"

// How each style looks. Light evens out where what's added in a frame is what fades in one.
struct Look {
	const char *name;
	uint8_t fades;			// Of 256, each frame
	uint8_t core;			// Added where a particle is
	uint8_t halo;			// And around it
	uint8_t motes;			// How many of them move behind the digits
	uint8_t stops[8][4];	// The colours of its light, from dark to bright: from which light on, red, green, blue
};

static const Look looks[LiveClock::STYLES] = {
	// Night, the violet tops of the rays, blue-green, the green of the lights and their white heart
	{ "aurora", 43, 24, 10, 14, { { 0, 0, 0, 0 }, { 26, 10, 4, 40 }, { 62, 62, 20, 128 }, { 96, 20, 92, 132 },
		{ 134, 10, 176, 100 }, { 190, 40, 240, 96 }, { 236, 120, 255, 150 }, { 255, 224, 255, 220 } } },
	{ "fire", 0, 58, 22, 24, { { 0, 0, 0, 0 }, { 30, 34, 4, 0 }, { 70, 130, 14, 0 }, { 120, 226, 58, 0 },
		{ 168, 255, 128, 8 }, { 212, 255, 200, 40 }, { 242, 255, 240, 130 }, { 255, 255, 255, 220 } } },
	{ "stars", 40, 19, 9, 60, { { 0, 0, 0, 0 }, { 24, 6, 8, 34 }, { 60, 22, 34, 110 }, { 100, 50, 90, 200 },
		{ 145, 100, 160, 255 }, { 190, 170, 210, 255 }, { 230, 230, 240, 255 }, { 255, 255, 250, 235 } } },
	{ "rain", 62, 32, 18, 48, { { 0, 0, 0, 0 }, { 22, 2, 12, 26 }, { 58, 6, 44, 84 }, { 100, 10, 96, 150 },
		{ 146, 24, 160, 210 }, { 190, 90, 214, 240 }, { 230, 180, 242, 255 }, { 255, 240, 255, 255 } } },
	{ "lightning", 84, 46, 20, 0, { { 0, 0, 0, 0 }, { 20, 14, 6, 34 }, { 56, 56, 26, 120 }, { 100, 110, 64, 220 },
		{ 146, 150, 120, 255 }, { 190, 200, 184, 255 }, { 230, 236, 230, 255 }, { 255, 255, 255, 255 } } },
	{ "sand", 96, 62, 26, 30, { { 0, 0, 0, 0 }, { 24, 26, 14, 4 }, { 60, 84, 48, 14 }, { 104, 150, 92, 30 },
		{ 148, 206, 140, 52 }, { 190, 240, 186, 84 }, { 230, 255, 224, 140 }, { 255, 255, 246, 210 } } },
	{ "lava", 34, 16, 17, 0, { { 0, 0, 0, 0 }, { 30, 34, 0, 30 }, { 66, 96, 4, 60 }, { 106, 176, 16, 60 },
		{ 146, 236, 60, 30 }, { 190, 255, 140, 20 }, { 230, 255, 214, 60 }, { 255, 255, 250, 180 } } },
	// A liquid's colours are for how its surface lies: from facing down, over level at 128, to facing up.
	// The first is what's around it. This one mirrors a dark ground, the horizon and a bright sky.
	{ "mercury", 0, 0, 0, 12, { { 0, 0, 0, 0 }, { 1, 6, 8, 12 }, { 60, 40, 48, 60 }, { 112, 120, 134, 150 },
		{ 128, 150, 166, 184 }, { 146, 64, 76, 94 }, { 186, 206, 220, 234 }, { 255, 255, 255, 255 } } },
	{ "goo", 0, 0, 0, 14, { { 0, 226, 146, 52 }, { 1, 30, 14, 10 }, { 100, 8, 5, 8 }, { 128, 14, 10, 16 },
		{ 160, 34, 26, 38 }, { 196, 80, 66, 84 }, { 222, 210, 190, 196 }, { 255, 255, 250, 244 } } },
	// The cards up to 127, and what's printed on them
	{ "flip", 0, 0, 0, 0, { { 0, 0, 0, 0 }, { 10, 9, 9, 11 }, { 70, 34, 36, 41 }, { 127, 66, 70, 78 },
		{ 128, 40, 38, 34 }, { 170, 120, 116, 104 }, { 220, 214, 208, 192 }, { 255, 255, 250, 236 } } },
	{ "code", 0, 0, 0, 0, { { 0, 0, 0, 0 }, { 30, 0, 36, 10 }, { 80, 0, 100, 28 }, { 130, 6, 160, 48 },
		{ 180, 28, 222, 76 }, { 215, 80, 255, 120 }, { 236, 160, 255, 184 }, { 255, 232, 255, 236 } } },
	// Four colours of lamps, each from the panel around it to its brightest
	{ "console", 0, 0, 0, 0, { { 0, 9, 10, 13 }, { 63, 255, 206, 120 }, { 64, 9, 10, 13 }, { 127, 255, 112, 60 },
		{ 128, 9, 10, 13 }, { 191, 120, 214, 255 }, { 192, 9, 10, 13 }, { 255, 240, 244, 255 } } },
	// Black and glossy, in a clear liquid with a light behind it
	{ "ferro", 0, 0, 0, 9, { { 0, 236, 232, 220 }, { 1, 34, 34, 40 }, { 90, 4, 4, 6 }, { 150, 10, 10, 14 },
		{ 186, 34, 36, 46 }, { 214, 96, 102, 120 }, { 238, 214, 222, 236 }, { 255, 255, 255, 255 } } },
	// Blue-white LEDs, and from 128 the red ones around them, each from the circuit board to its brightest
	{ "supercomputer", 0, 0, 0, 0, { { 0, 1, 2, 12 }, { 36, 6, 18, 84 }, { 84, 30, 84, 236 }, { 127, 226, 240, 255 },
		{ 128, 1, 2, 12 }, { 176, 120, 8, 8 }, { 220, 255, 44, 24 }, { 255, 255, 176, 150 } } },
	// See setBalloonColors()
	{ "balloon", 0, 0, 0, 0, { { 0, 0, 0, 0 }, { 32, 0, 0, 0 }, { 64, 0, 0, 0 }, { 96, 0, 0, 0 },
		{ 128, 0, 0, 0 }, { 160, 0, 0, 0 }, { 200, 0, 0, 0 }, { 255, 0, 0, 0 } } },
	// See setNixieColors()
	{ "nixie", 0, 0, 0, 0, { { 0, 0, 0, 0 }, { 32, 0, 0, 0 }, { 64, 0, 0, 0 }, { 96, 0, 0, 0 },
		{ 128, 0, 0, 0 }, { 160, 0, 0, 0 }, { 200, 0, 0, 0 }, { 255, 0, 0, 0 } } },
	{ "nixie_bare", 0, 0, 0, 0, { { 0, 0, 0, 0 }, { 32, 0, 0, 0 }, { 64, 0, 0, 0 }, { 96, 0, 0, 0 },
		{ 128, 0, 0, 0 }, { 160, 0, 0, 0 }, { 200, 0, 0, 0 }, { 255, 0, 0, 0 } } },
	// See setSceneColors()
#define SCENE(name) { name, 0, 0, 0, 0, { { 0, 0, 0, 0 }, { 32, 0, 0, 0 }, { 64, 0, 0, 0 }, { 96, 0, 0, 0 }, \
		{ 128, 0, 0, 0 }, { 160, 0, 0, 0 }, { 200, 0, 0, 0 }, { 255, 0, 0, 0 } } }
	SCENE("terminal"),
	SCENE("sandglass"),
	SCENE("shoal"),
	SCENE("blackhole"),
	SCENE("cat"),
	SCENE("zen"),
	SCENE("pinart"),
	SCENE("blockfall"),
	SCENE("paint"),
	SCENE("skyline"),
	SCENE("jelly"),
	SCENE("ufo"),
#undef SCENE
};

static bool same(const char *a, const char *b) {
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *a == *b;
}

LiveClock::Style LiveClock::styleOf(const char *name) {
	uint8_t s = 0;
	while (s < STYLES && !same(looks[s].name, name)) {
		s++;
	}
	return (Style)s;
}

uint32_t LiveClock::random(uint32_t below) {
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed % below;
}

// Roughly a sine, -256 to 256, of an angle where 256 is a whole turn
int16_t LiveClock::wave(uint8_t angle) {
	int16_t a = angle & 127;
	int16_t v = (a * (128 - a)) >> 4;
	return angle & 128 ? -v : v;
}

// How high the northern lights' curtain hangs at x pixels from the left of the first display, 0-255:
// folds that drift
uint8_t LiveClock::curtain(int32_t x) const {
	int16_t slow = wave((uint8_t)(x + frame));
	int16_t mid = wave((uint8_t)(x * 3 - frame * 2 + 60));
	int16_t fine = wave((uint8_t)(x * 11 + frame * 3));
	int16_t v = 118 + slow / 4 + mid / 5 + fine / 7;
	return v < 0 ? 0 : v > 255 ? 255 : v;
}

static_assert(LiveClock::POINTS == LIVE_POINTS, "See live-glyphs.mjs");
const uint8_t (*LiveClock::pointsOf(char glyph))[2] {
	return livePoints(glyph);
}

void LiveClock::begin(Style style, uint8_t *buffer, uint32_t seed) {
	this->style = style;
	this->seed = seed ? seed : 1;
	light = buffer;
	shown = buffer + BUFFER_SIZE / 3;

	for (uint8_t d = 0; d < DISPLAYS; d++) {
		for (uint8_t i = 0; i < PARTICLES; i++) {
			Particle &p = particles[d][i];
			p.x = random(WIDTH) * UNIT;
			p.y = (HEIGHT - 1 - random(HEIGHT / 3)) * UNIT;		// They rise into place from the ground
			p.vx = p.vy = 0;
			p.at = (uint32_t)i * 65536 / PARTICLES;
			p.phase = random(256);
			p.pace = random(256);
		}
	}
	for (Mote &m : motes) {
		newMote(m, true);
	}
	if (isNixie()) {
		beginNixie();
	} else if (isScene()) {
		beginScene();
	}
	resetColors();
	useColors();
	bufferLost();
}

void LiveClock::bufferLost() {
	for (size_t i = 0; i < BUFFER_SIZE; i++) {
		light[i] = 0;
	}
	for (uint8_t d = 0; d < DISPLAYS; d++) {
		stale[d] = true;
		masked[d] = false;
	}
}

void LiveClock::setGlyph(uint8_t display, char glyph) {
	if (glyphs[display] == glyph) {
		return;
	}
	if (glyphs[display] == NONE) {
		stale[display] = true;
	}
	glyphs[display] = glyph;
	if (shapes[display] == ':' && (glyph == ':' || glyph == ' ')) {
		return;
	}
	if (isScene()) {
		flipFrom[display] = shapes[display];
		changeScene(display);
		shapes[display] = glyph;
		morph[display] = 18;
		return;
	}
	if (style == FLIP) {
		flipFrom[display] = shapes[display];
		flip[display] = flipFrom[display] == NONE ? FLIP_FRAMES : 0;
	}
	if (isNixie()) {
		flipFrom[display] = shapes[display];
		flip[display] = flipFrom[display] == NONE || flipFrom[display] == ' ' ? NIXIE_OUT : 0;
	}
	if (style == BALLOON) {
		flipFrom[display] = shapes[display];
		flip[display] = flipFrom[display] == NONE || flipFrom[display] == ' ' ? POP_ENTERS : 0;
		hueFrom[display] = hues[display];
		uint8_t left = display > 0 ? hues[display - 1] : 255, right = display < DISPLAYS - 1 ? hues[display + 1] : 255;
		do {		// Another colour than it was, and than the ones beside it
			hues[display] = random(8);
		} while (hues[display] == hueFrom[display] || hues[display] == left || hues[display] == right);
		cameFrom[display] = random(8);
	}
	shapes[display] = glyph;
	masked[display] = false;
	morph[display] = style == BALLOON ? POP_FRAMES : isNixie() ? NIXIE_FRAMES : MORPH_FRAMES;

	// Blown apart, then they find their new places
	for (Particle &p : particles[display]) {
		int16_t sideways = (int16_t)random(5 * UNIT) - 5 * UNIT / 2, away = random(4 * UNIT);
		switch (style) {
			case STARS:		// From the middle, as if flown through
				p.vx += (p.x - WIDTH * UNIT / 2) / 6;
				p.vy += (p.y - HEIGHT * UNIT / 2) / 6;
				break;
			case RAIN:		// Washed down
				p.vx += sideways / 2;
				p.vy += away * 2;
				break;
			case SAND:		// It falls, see moveParticles()
				p.vx = sideways / 2;
				p.vy = away / 2;
				break;
			case MERCURY:	// It gives way first
			case GOO:
			case FERRO:
				p.vx += sideways / 5;
				p.vy += away / 3;
				break;
			case LAVA:
				p.vx += sideways / 2;
				p.vy -= away / 3;
				break;
			case LIGHTNING:
				p.vx += sideways * 2;
				p.vy += sideways * (away & 1 ? 2 : -2);
				break;
			default:
				p.vx += sideways;
				p.vy -= away;
				break;
		}
	}
}

uint16_t* LiveClock::resetColors() {
	if (style == BALLOON) {
		setBalloonColors();
		return colors;
	}
	if (isNixie()) {
		setNixieColors();
		return colors;
	}
	if (isScene()) {
		setSceneColors();
		return colors;
	}
	const uint8_t (*stops)[4] = looks[style].stops;
	uint8_t s = 0;
	for (uint16_t i = 0; i < COLORS; i++) {
		if (i > stops[s + 1][0]) {
			s++;
		}
		int16_t span = stops[s + 1][0] - stops[s][0], at = i - stops[s][0], rgb[3];
		for (uint8_t c = 0; c < 3; c++) {
			rgb[c] = stops[s][c + 1] + (stops[s + 1][c + 1] - stops[s][c + 1]) * at / span;
		}
		colors[i] = (rgb[0] >> 3) << 11 | (rgb[1] >> 2) << 5 | rgb[2] >> 3;
	}
	return colors;
}

void LiveClock::useColors() {
	for (uint16_t &c : colors) {
		c = c << 8 | c >> 8;	// As the displays take them
	}
	for (bool &s : stale) {
		s = true;
	}
}

// Light at x, y in 1/32 pixels, shared between the four cells around it
void LiveClock::add(uint8_t *grid, int16_t x, int16_t y, uint8_t amount) {
	const int16_t size = CELL * UNIT;
	if (x < 0 || y < 0 || x >= (COLUMNS - 1) * size || y >= (ROWS - 1) * size) {
		return;
	}
	int16_t column = x / size, row = y / size;
	int16_t right = x - column * size, below = y - row * size;	// 0-95
	uint8_t *cell = grid + row * COLUMNS + column;

	uint16_t parts[4] = {
		(uint16_t)((size - right) * (size - below) / 36 * amount >> 8), (uint16_t)(right * (size - below) / 36 * amount >> 8),
		(uint16_t)((size - right) * below / 36 * amount >> 8), (uint16_t)(right * below / 36 * amount >> 8)
	};
	uint8_t *cells[4] = { cell, cell + 1, cell + COLUMNS, cell + COLUMNS + 1 };
	for (uint8_t i = 0; i < 4; i++) {
		uint16_t v = *cells[i] + parts[i];
		*cells[i] = v > 255 ? 255 : v;
	}
}

void LiveClock::addAround(uint8_t *grid, int16_t x, int16_t y, uint8_t amount) {
	const int16_t near = CELL * UNIT;
	add(grid, x - near, y, amount);
	add(grid, x + near, y, amount);
	add(grid, x, y - near, amount);
	add(grid, x, y + near, amount);
}

// The same for x from the left of the first display, on the display it's on
void LiveClock::addPast(int16_t x, int16_t y, uint8_t amount) {
	if (x < 0 || x >= DISPLAYS * WIDTH * UNIT) {
		return;
	}
	uint8_t d = x / (WIDTH * UNIT);
	if (glyphs[d] != NONE) {
		add(lightOf(d), x - d * WIDTH * UNIT, y, amount);
	}
}

void LiveClock::fade(uint8_t d) {
	uint8_t *cell = lightOf(d), fades = looks[style].fades;
	for (int16_t i = 0; i < COLUMNS * ROWS; i++) {
		uint8_t v = cell[i];
		if (v > 0) {
			v -= v * fades >> 8;
			cell[i] = v > 0 ? v - 1 : 0;
		}
	}
}

// Fire: the light of each cell goes up one, spreads and cools
void LiveClock::burn(uint8_t d) {
	uint8_t *cell = lightOf(d);
	for (int16_t row = 0; row < ROWS; row++, cell += COLUMNS) {
		uint32_t dice = random(0xffffffff);
		for (int16_t c = 0; c < COLUMNS; c++) {
			if (row == ROWS - 1) {
				cell[c] = cell[c] / 2;
				continue;
			}
			const uint8_t *below = cell + COLUMNS + c;
			uint16_t v = 2 * below[0] + (c > 0 ? below[-1] : 0) + (c < COLUMNS - 1 ? below[1] : 0);
			v = v * 60 >> 8;		// Of 64: it cools by a sixteenth
			uint8_t cool = dice >> (c & 27) & 9;
			cell[c] = v > cool ? v - cool : 0;
		}
	}
}

// A faint curtain in the sky behind the digits, whose lower edge waves on from display to display
void LiveClock::drawSky(uint8_t d) {
	uint8_t *grid = lightOf(d);
	for (int16_t column = 0; column < COLUMNS; column++) {
		int32_t x = (int32_t)d * WIDTH + column * CELL;
		int16_t edge = 38 + wave((uint8_t)((x >> 1) + (frame >> 2))) / 20 + wave((uint8_t)(x - (frame >> 1))) / 40;	// Row
		int16_t height = 14 + (curtain(x * 2) >> 3);
		uint8_t strength = 3 + (curtain(x + 300) * 17 >> 8);
		for (int16_t i = 0; i < height; i++) {
			int16_t row = edge - i;
			if (row >= 0 && row < ROWS) {
				uint8_t &cell = grid[row * COLUMNS + column];
				uint16_t v = cell + strength * (height - i) / height;
				cell = v > 255 ? 255 : v;
			}
		}
	}
}

// Sparks that jump along the strokes, and now and then a flash from the sky
void LiveClock::drawBolts(uint8_t d) {
	uint8_t *grid = lightOf(d);
	const uint8_t (*points)[2] = livePoints(shapes[d]);

	if (points != nullptr && glyphs[d] != ' ') {
		uint8_t i = random(LIVE_POINTS);
		int16_t x = points[i][0] * UNIT, y = points[i][1] * UNIT;
		int16_t vx = (int16_t)random(8 * UNIT) - 4 * UNIT, vy = (int16_t)random(8 * UNIT) - 4 * UNIT;
		for (uint8_t n = 6 + random(10); n > 0; n--) {
			for (uint8_t part = 0; part < 2; part++) {
				add(grid, x, y, 170);
				x += vx / 2 + (int16_t)random(4 * UNIT) - 2 * UNIT;
				y += vy / 2 + (int16_t)random(4 * UNIT) - 2 * UNIT;
			}
		}
	}

	if (random(70) == 0) {
		int16_t x = random(WIDTH) * UNIT;
		for (int16_t y = 0; y < HEIGHT * UNIT; y += 2 * UNIT) {
			add(grid, x, y, 230);
			x += (int16_t)random(6 * UNIT) - 3 * UNIT;
			if (random(14) == 0) {		// A branch
				int16_t bx = x, by = y, way = random(2) ? UNIT : -UNIT;
				for (uint8_t n = 12; n > 0; n--) {
					add(grid, bx, by, 130);
					bx += way * 2 + (int16_t)random(3 * UNIT) - 3 * UNIT / 2;
					by += 2 * UNIT;
				}
			}
		}
	}
}

// The sand on the ground, that goes on from display to display and shifts slowly
void LiveClock::drawDune(uint8_t d) {
	uint8_t *grid = lightOf(d);
	for (int16_t column = 0; column < COLUMNS; column++) {
		int32_t x = (int32_t)d * WIDTH + column * CELL;
		int16_t top = ROWS - 7 + wave((uint8_t)((x >> 1) + (frame >> 5))) / 70 + wave((uint8_t)(x + 40)) / 130;
		for (int16_t row = top; row < ROWS; row++) {
			uint8_t v = row == top ? 104 : 84 - (row - top) * 7 + ((x * 7 + row * 13) & 15);
			uint8_t &cell = grid[row * COLUMNS + column];
			cell = cell > v ? cell : v;
		}
	}
}

// Blobs that rise and sink behind the digits, and melt together where they meet
void LiveClock::drawBubbles(uint8_t d) {
	uint8_t *grid = lightOf(d);
	int16_t x[4], y[4], size[4];
	for (uint8_t b = 0; b < 4; b++) {
		uint8_t turn = (frame >> 1) + b * 67 + d * 41;
		x[b] = COLUMNS / 2 + wave(turn * (b & 1 ? 1 : 2) + b * 90) * 15 / 256;
		y[b] = ROWS / 2 + wave((uint8_t)((frame * (b + 2) >> 3) + b * 53 + d * 97)) * 36 / 256;
		size[b] = 38 + b * 16;
	}
	for (int16_t row = 0; row < ROWS; row++) {
		for (int16_t column = 0; column < COLUMNS; column++) {
			int32_t near = 0;
			for (uint8_t b = 0; b < 4; b++) {
				int16_t dx = column - x[b], dy = row - y[b];
				near += size[b] * 64 / (dx * dx + dy * dy + 6);
			}
			uint8_t v = near < 34 ? 0 : near > 134 ? 104 : 24 + (near - 34) * 4 / 5;
			uint8_t &cell = grid[row * COLUMNS + column];
			cell = cell > v ? cell : v;
		}
	}
}

// How many spikes of ferrofluid fit along a digit, 13 pixels apart
static uint8_t spikesOn(const uint8_t (*points)[2]) {
	uint16_t length = 0;
	for (uint8_t i = 1; i < LIVE_POINTS; i++) {
		int16_t dx = points[i][0] - points[i - 1][0], dy = points[i][1] - points[i - 1][1];
		dx = dx < 0 ? -dx : dx;
		dy = dy < 0 ? -dy : dy;
		length += dx + dy > 14 ? 0 : dx > dy ? dx + dy * 3 / 8 : dy + dx * 3 / 8;
	}
	uint16_t spikes = length / 13;
	return spikes < 3 ? 3 : spikes > 40 ? 40 : spikes;
}

void LiveClock::moveParticles(uint8_t d) {
	uint8_t *grid = lightOf(d);
	const uint8_t (*points)[2] = livePoints(shapes[d]);
	const Look &look = looks[style];
	bool dark = glyphs[d] == ' ';
	bool settling = morph[d] > 0;
	if (settling) {
		morph[d]--;
	}

	bool liquid = isLiquid();

	uint8_t n = 0, spikes = style == FERRO && points != nullptr ? spikesOn(points) : 0;
	for (Particle &p : particles[d]) {
		uint8_t number = n++;
		p.phase += liquid ? 2 : 3 + (p.pace & 3);

		int32_t tx, ty;
		uint8_t flat = 0;		// How level the stroke is here, 0-255: rays rise from level ones
		if (points == nullptr) {
			// Nothing to show: they glimmer low over the ground
			tx = (int32_t)(p.at >> 9) * UNIT + wave(p.phase) / 8;
			ty = (HEIGHT - 10 - (p.pace >> 3)) * UNIT + wave(p.phase + p.pace) / 2;
			if (liquid) {
				ty = (HEIGHT + 6) * UNIT;	// In the pool
			}
		} else {
			// To and fro along a part of the stroke, not past its ends
			int32_t place = p.at + (style == SAND || style == FERRO ? 0 : (int32_t)wave((frame >> 1) + p.pace) * 7);
			int8_t lane = (int8_t)(number % 3) - 1;
			if (style == FERRO && number < 3 * spikes) {
				// Three rows of spikes along the stroke, those of the middle one between the others
				place = (number / 3 * 2 + (lane == 0 ? 1 : 0)) * 65535L / (2 * spikes - 1);
			}
			place = place < 0 ? 0 : place > 65535 ? 65535 : place;
			uint32_t at = (uint32_t)place * LIVE_POINTS;
			uint8_t i = at >> 16, next = i + 1 < LIVE_POINTS ? i + 1 : i;
			int16_t part = (at & 0xffff) >> 11;		// 0-31
			int16_t dx = points[next][0] - points[i][0], dy = points[next][1] - points[i][1];
			int16_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
			if (ax + ay > 14) {
				dx = dy = 0;		// From one stroke to another
			} else if (ax + ay > 0) {
				flat = 30 + 225 * ax / (ax + ay);
			}
			// Spread over the width of the stroke, more at the sides than the middle
			tx = points[i][0] * UNIT + dx * part + wave(p.pace * 7) / 3;
			ty = points[i][1] * UNIT + dy * part + wave(p.pace * 13 + 64) / 3;
			if (style == LIGHTNING) {
				tx += (int16_t)random(3 * UNIT) - 3 * UNIT / 2;
				ty += (int16_t)random(3 * UNIT) - 3 * UNIT / 2;
			} else if (liquid) {			// It wobbles as a whole, more to the sides at the top
				tx = points[i][0] * UNIT + dx * part + wave(points[i][1] + (frame << 1) + d * 40) / 10;
				ty = points[i][1] * UNIT + dy * part + wave(points[i][0] * 2 + (frame * 3) + d * 90) / 14;
				if (style == FERRO && ax + ay > 0 && number < 3 * spikes) {
					int16_t length = ax > ay ? ax + ay * 3 / 8 : ay + ax * 3 / 8;
					tx = points[i][0] * UNIT + dx * part - (int32_t)dy * lane * 10 * UNIT / length;
					ty = points[i][1] * UNIT + dy * part + (int32_t)dx * lane * 10 * UNIT / length;
				}
			} else if (style != SAND) {		// Never quite still
				uint8_t wide = style == LAVA ? 2 : 6;
				tx += wave(p.phase) / wide;
				ty += wave(p.phase * 2 + p.pace) / (wide + 1);
			}
		}

		if (style == SAND) {
			// It falls out of the old digit, and new sand from above into the new one
			if (morph[d] > MORPH_FRAMES - 6) {
				p.vy += 2 * UNIT;
				p.x += p.vx;
				p.y = p.y + p.vy > HEIGHT * UNIT ? HEIGHT * UNIT : p.y + p.vy;
			} else if (morph[d] == MORPH_FRAMES - 6 && settling) {
				p.x = tx;
				p.y = -(int16_t)random(50) * UNIT;
			} else {
				p.x = tx;
				p.y = p.y + 34 * UNIT < ty && settling ? p.y + 34 * UNIT : ty;
			}
		} else {
			// A spring to its place, looser while the digit forms
			int32_t fx = tx - p.x, fy = ty - p.y;
			uint8_t keeps = settling ? 11 : 6, pull = settling ? 4 : 5;
			if (liquid) {
				// Thick: some of it is slower than the rest, which draws threads
				keeps = 9;
				pull = settling ? 1 + (p.pace & 3) : 4;
			}
			p.vx = (p.vx * keeps + fx * pull) / 16;
			p.vy = (p.vy * keeps + fy * pull) / 16;
			p.x += p.vx;
			p.y += p.vy;
		}

		if (style == FERRO && points != nullptr) {
			// Smooth while it flows. Then the magnet has it, and spikes stand up that swell in waves.
			uint8_t held = morph[d] < 7 ? 7 - morph[d] : 0;
			bool spike = number < 3 * spikes;
			addBlob(grid, p.x, p.y, spike ? 13 - held * 12 / 7 : 13 - held / 2);
			if (held && spike) {
				addSpike(grid, p.x, p.y, (190 + wave(p.x / UNIT + p.y / UNIT - (frame << 2)) / 5) * held / 7);
			}
			continue;
		}
		if (liquid) {
			addBlob(grid, p.x, p.y);
			continue;
		}

		if (dark) {
			add(grid, p.x, p.y, 5 + (wave(p.phase) >> 6));
			continue;
		}

		if (style == STARS) {
			// Each twinkles in its own time, one in five a lot
			int16_t twinkle = wave(p.phase + p.pace);
			bool big = p.pace % 5 == 0;
			add(grid, p.x, p.y, look.core + (twinkle > 0 && big ? twinkle >> 2 : 0));
			addAround(grid, p.x, p.y, look.halo + (twinkle > 160 && big ? 16 : 0));
			continue;
		}

		add(grid, p.x, p.y, look.core + (wave(p.phase) >> 6));
		addAround(grid, p.x, p.y, look.halo);

		if (style == LAVA) {
			addAround(grid, p.x + 2 * CELL * UNIT, p.y, 3);
			addAround(grid, p.x - 2 * CELL * UNIT, p.y, 3);
		} else if (style == AURORA) {
			uint8_t height = (uint32_t)curtain((int32_t)d * WIDTH + p.x / UNIT) * flat * 5 >> 13;	// 0-39 cells
			const uint16_t amount = 19 * 16;
			int16_t y = p.y;
			for (uint8_t i = 1; i <= height; i++) {
				y -= CELL * UNIT;
				add(grid, p.x, y, (amount - amount * i / (height + 1)) >> 4);
			}
		}
	}
}

// The waves of the pool: each column is pulled to the level of the ones beside it
void LiveClock::moveSurface() {
	const int16_t all = DISPLAYS * COLUMNS;
	for (int16_t c = 0; c < all; c++) {
		int16_t left = surface[c > 0 ? c - 1 : c], right = surface[c < all - 1 ? c + 1 : c];
		int32_t v = rising[c] + (left + right - 2 * surface[c]) * 5 / 16 - surface[c] / 60;
		int16_t beside = rising[c > 0 ? c - 1 : c];		// Thick, so small ripples die out
		v += (beside - v) / 6;
		rising[c] = v - v / 24;
	}
	for (int16_t c = 0; c < all; c++) {
		int16_t s = surface[c] + rising[c];
		surface[c] = s > 140 ? 140 : s < -120 ? -120 : s;
	}
}

// Fills what's below the surface, more with every row so that the edge can be drawn between the cells
void LiveClock::drawPool(uint8_t d) {
	uint8_t *grid = lightOf(d);
	for (int16_t column = 0; column < COLUMNS; column++) {
		int32_t x = (int32_t)d * WIDTH + column * CELL;
		int16_t level = (HEIGHT - 17) * UNIT - surface[d * COLUMNS + column] + wave((uint8_t)(x + (frame << 1))) / 9;
		for (int16_t row = ROWS - 11; row < ROWS; row++) {
			int32_t deep = row * CELL * UNIT - level;		// Steep at the surface, then flat
			deep = deep > 256 ? 256 : deep;
			deep = 70 + (deep < 0 ? deep : deep * (512 - deep) >> 9);
			uint8_t &cell = grid[row * COLUMNS + column];
			cell += deep > 0 ? deep * (255 - cell) >> 8 : 0;
		}
	}
}

// A blob of liquid of 14 pixels around x, y, most in the middle. One alone is just too little to see.
void LiveClock::addBlob(uint8_t *grid, int16_t x, int16_t y, uint8_t much) {
	const int16_t size = CELL * UNIT;
	const int32_t reach = 56 * 56;		// In quarters of a pixel
	int16_t column = (x + size / 2) / size, row = (y + size / 2) / size;
	for (int16_t r = row - 5; r <= row + 5; r++) {
		if (r < 0 || r >= ROWS) {
			continue;
		}
		int32_t dy = (r * size - y) * 4 / UNIT, most = reach - dy * dy;
		if (most <= 0) {
			continue;
		}
		for (int16_t c = column - 5; c <= column + 5; c++) {
			if (c < 0 || c >= COLUMNS) {
				continue;
			}
			int32_t dx = (c * size - x) * 4 / UNIT, near = (most - dx * dx) >> 4;
			if (near > 0) {
				uint8_t &cell = grid[r * COLUMNS + c];
				cell += (near * near * much >> 13) * (255 - cell) >> 8;	// Never full, so never flat
			}
		}
	}
}

// A cone of 10 pixels around x, y, much high
void LiveClock::addSpike(uint8_t *grid, int16_t x, int16_t y, uint8_t much) {
	const int16_t size = CELL * UNIT, reach = 10 * UNIT;
	int16_t column = (x + size / 2) / size, row = (y + size / 2) / size;
	for (int16_t r = row - 4; r <= row + 4; r++) {
		for (int16_t c = column - 4; c <= column + 4; c++) {
			if (r < 0 || r >= ROWS || c < 0 || c >= COLUMNS) {
				continue;
			}
			int16_t dx = c * size - x, dy = r * size - y;
			dx = dx < 0 ? -dx : dx;
			dy = dy < 0 ? -dy : dy;
			int16_t near = reach - (dx > dy ? dx + dy * 3 / 8 : dy + dx * 3 / 8);
			if (near > 0) {
				uint8_t &cell = grid[r * COLUMNS + c];
				cell += (int32_t)near * much / reach * (255 - cell) >> 8;
			}
		}
	}
}

// Drops that let go of the digits and fall into the pool. Ferrofluid's go the other way: the magnets
// pull them up. Draws them on some displays; everything moves less often when it's slow.
void LiveClock::moveDrops(uint8_t displays, bool move) {
	bool rise = style == FERRO;
	for (uint8_t i = 0; i < looks[style].motes; i++) {
		Mote &m = motes[i];
		if (m.phase > 0) {		// Not yet
			m.phase -= move ? 1 : 0;
			if (move && m.phase == 0) {
				uint8_t d = random(DISPLAYS);
				const Particle &p = particles[d][random(PARTICLES)];
				if (glyphs[d] == NONE || morph[d] > 0 || p.y > (HEIGHT - 30) * UNIT) {
					m.phase = 20;
					continue;
				}
				m.x = d * WIDTH * UNIT + p.x;
				m.y = rise ? (HEIGHT - 14) * UNIT : p.y;
				m.to = p.y;
				m.speed = 6;
			}
			continue;
		}
		if (move) {
			m.speed += m.speed < 200 ? 5 + m.speed / 12 : 0;
			m.y += rise ? -(m.speed / 2) : m.speed;
		}
		uint8_t d = m.x / (WIDTH * UNIT);
		int16_t x = m.x - d * WIDTH * UNIT;
		int16_t column = d * COLUMNS + x / (CELL * UNIT);
		if (rise ? m.y < m.to || glyphs[d] == NONE : m.y > (HEIGHT - 10) * UNIT || glyphs[d] == NONE) {
			for (int16_t c = column - 4; c <= column + 4; c++) {
				if (!rise && c >= 0 && c < DISPLAYS * COLUMNS) {
					rising[c] -= (5 - (c < column ? column - c : c - column)) * (4 + m.speed / 24);
				}
			}
			m.phase = 30 + random(200);
			continue;
		}
		if (!(displays >> d & 1)) {
			continue;
		}
		uint8_t *grid = lightOf(d);
		addBlob(grid, x, m.y);
		addBlob(grid, x, m.y);
		addBlob(grid, x, m.y - 5 * UNIT);
		addBlob(grid, x, m.y + UNIT);
	}
}

// How far a card has turned in each frame, as the part of its height that shows, of 256: the upper half of
// the old card falls to level, then the lower half of the new one to below, where it bounces
static const uint8_t FLIP_LEVEL = 5;
static const uint16_t flipHeights[] = { 250, 232, 196, 138, 62, 56, 146, 214, 256, 238, 256 };

static const int16_t CARD_LEFT = 8, CARD_RIGHT = 126, CARD_TOP = 13, CARD_BOTTOM = 226, CARD_MIDDLE = 119;
static const int16_t CARD_HALF = CARD_MIDDLE - CARD_TOP;

// One row of pixels of a display's cards
void LiveClock::flipRow(uint8_t d, int16_t y, uint16_t *pixels) {
	for (int16_t x = 0; x < WIDTH; x++) {
		pixels[x] = colors[0];
	}

	// The pins the cards turn on
	int16_t fromMiddle = y - CARD_MIDDLE;
	bool upper = fromMiddle < 0;
	int16_t away = upper ? -fromMiddle : fromMiddle;
	if (away < 11) {
		uint8_t shine = 200 - away * 12 - (upper ? 0 : 40);
		for (int16_t x = 3; x < 12; x++) {
			pixels[x] = pixels[WIDTH - 1 - x] = colors[shine];
		}
	}

	// The cards under these stick out a little
	if (y > CARD_BOTTOM && y <= CARD_BOTTOM + 7) {
		int16_t in = 3 + (y - CARD_BOTTOM) / 2;
		for (int16_t x = CARD_LEFT + in; x <= CARD_RIGHT - in; x++) {
			pixels[x] = colors[(y - CARD_BOTTOM) % 3 == 0 ? 12 : 62];
		}
		return;
	}
	if (away < 2 || away > CARD_HALF) {
		return;
	}

	uint8_t at = flip[d];
	char glyph = shapes[d];
	int16_t source = away;		// How far from the middle on the card
	int16_t shade = upper ? 104 - away / 5 : 58 + away / 5;	// Lit from above
	bool falling = false;
	shade -= shade * clarity / 160;
	if (at < FLIP_FRAMES) {
		int16_t height = CARD_HALF * flipHeights[at] >> 8;
		bool first = at < FLIP_LEVEL;		// The upper half is falling
		if (upper == first && away <= height) {
			source = away * CARD_HALF / height;
			falling = true;
			glyph = first ? flipFrom[d] : shapes[d];
			shade = first ? shade * (120 + flipHeights[at] / 2) >> 8 : 40 + (shade * flipHeights[at] >> 8);
			shade = shade > 127 ? 127 : shade;
		} else if (!upper) {
			glyph = flipFrom[d];
			shade = shade * (first ? 256 : 330 - flipHeights[at] / 2) >> 8;	// In the shadow of the other
			shade = shade > 90 ? 90 : shade;
		} else if (first) {
			shade = shade * (160 + (256 - flipHeights[at]) / 3) >> 8;
		}
		if (falling && away >= height - 1) {
			shade = 127;	// The edge catches the light
		}
	}

	// Round corners
	int16_t in = 0, corner = source - (CARD_HALF - 8);
	if (corner > 0) {
		in = corner * corner / 9;
	}
	for (int16_t x = CARD_LEFT + in; x <= CARD_RIGHT - in; x++) {
		pixels[x] = colors[shade];
	}

	// What's on it. Its light and dark follow the card's.
	const uint8_t *spans = cardRow(glyph, upper ? CARD_MIDDLE - source : CARD_MIDDLE + source);
	if (spans != nullptr) {
		uint8_t bright = 150 + shade * 105 / 127;
		uint16_t ink = colors[bright + (255 - bright) * clarity / 100];
		for (uint8_t n = *spans++; n > 0; n--, spans += 2) {
			for (int16_t x = spans[0]; x < spans[1]; x++) {
				pixels[x] = ink;
			}
		}
	}
}

// Only the half that something falls on, if it's falling
void LiveClock::renderFlip(uint8_t d, int16_t bottom, Push push, void *context) {
	int16_t from = 0, to = HEIGHT;
	if (!stale[d]) {
		if (flipDrawn[d] == flip[d]) {
			return;
		}
		bool upper = flip[d] < FLIP_LEVEL, last = flipDrawn[d] < FLIP_LEVEL;
		if (flip[d] > flipDrawn[d] && upper == last) {
			from = upper ? CARD_TOP : CARD_MIDDLE;
			to = upper ? CARD_MIDDLE : CARD_BOTTOM + 1;
		}
	}
	stale[d] = false;
	flipDrawn[d] = flip[d];

	uint16_t pixels[WIDTH];
	for (int16_t y = from; y < to && y < bottom; y++) {
		flipRow(d, y, pixels);
		push(context, 0, y, WIDTH, 1, pixels);
	}
}

const LiveClock::Tiles LiveClock::codeTiles = { 6, 8, 22, 30, 1, 0 };
const LiveClock::Tiles LiveClock::consoleTiles = { 8, 8, 16, 30, 3, 0 };
const LiveClock::Tiles LiveClock::blinkerTiles = { 9, 8, 14, 30, 2, 4 };

// Which tiles are in the digit: those near its strokes
void LiveClock::maskTiles(uint8_t d) {
	const Tiles &t = tilesOf();
	uint8_t *mask = lightOf(d) + MOST_TILES;
	const int16_t reach = style == CODE ? 72 : 90;		// Squared
	for (uint16_t i = 0; i < t.columns * t.rows; i++) {
		mask[i] = 0;
	}
	masked[d] = true;
	const uint8_t (*points)[2] = livePoints(shapes[d]);
	if (points == nullptr) {
		return;
	}
	for (uint8_t p = 0; p < LIVE_POINTS; p++) {
		for (uint8_t row = 0; row < t.rows; row++) {
			int16_t dy = row * t.height + t.height / 2 - points[p][1];
			if (dy > 11 || dy < -11) {
				continue;
			}
			for (uint8_t column = 0; column < t.columns; column++) {
				int16_t dx = t.x(column, row) + t.width / 2 - points[p][0];
				if (dx * dx + dy * dy <= reach) {
					mask[row * t.columns + column] = 1;
				}
			}
		}
	}
}

// 5 x 7 pixels each, a row in a byte
static const uint8_t characters[][7] = {
	{ 0x1f, 0x01, 0x05, 0x06, 0x04, 0x08, 0x10 }, { 0x01, 0x02, 0x04, 0x0c, 0x14, 0x04, 0x04 },
	{ 0x04, 0x1f, 0x11, 0x01, 0x02, 0x04, 0x08 }, { 0x00, 0x1f, 0x04, 0x04, 0x04, 0x1f, 0x00 },
	{ 0x02, 0x1f, 0x02, 0x06, 0x0a, 0x12, 0x06 }, { 0x08, 0x1f, 0x09, 0x09, 0x09, 0x12, 0x06 },
	{ 0x04, 0x1f, 0x04, 0x1f, 0x04, 0x04, 0x04 }, { 0x0f, 0x09, 0x11, 0x01, 0x02, 0x04, 0x18 },
	{ 0x1f, 0x01, 0x01, 0x01, 0x01, 0x1f, 0x00 }, { 0x0a, 0x1f, 0x0a, 0x0a, 0x02, 0x04, 0x08 },
	{ 0x18, 0x01, 0x19, 0x01, 0x02, 0x1c, 0x00 }, { 0x1f, 0x01, 0x02, 0x04, 0x0a, 0x11, 0x00 },
	{ 0x08, 0x1f, 0x09, 0x0a, 0x08, 0x08, 0x07 }, { 0x15, 0x15, 0x15, 0x01, 0x02, 0x04, 0x08 },
	{ 0x08, 0x08, 0x0c, 0x0a, 0x09, 0x08, 0x08 }, { 0x04, 0x1f, 0x04, 0x04, 0x04, 0x08, 0x10 },
	{ 0x0a, 0x0a, 0x0a, 0x0a, 0x11, 0x11, 0x00 }, { 0x0e, 0x11, 0x19, 0x15, 0x13, 0x11, 0x0e },
	{ 0x0e, 0x11, 0x10, 0x08, 0x04, 0x02, 0x1f }, { 0x1f, 0x08, 0x04, 0x08, 0x10, 0x11, 0x0e },
	{ 0x1f, 0x10, 0x08, 0x04, 0x02, 0x02, 0x02 }, { 0x00, 0x04, 0x00, 0x1f, 0x00, 0x04, 0x00 },
	{ 0x00, 0x00, 0x1f, 0x00, 0x1f, 0x00, 0x00 }, { 0x04, 0x15, 0x0e, 0x1f, 0x0e, 0x15, 0x04 },
};
static const uint8_t CHARACTERS = sizeof(characters) / sizeof(characters[0]);

// In each column something falls that leaves characters behind. They fade, slower in the digit, where
// they also come back by themselves.
void LiveClock::stepCode(uint8_t d) {
	const Tiles &t = codeTiles;
	uint8_t *level = lightOf(d), *mask = level + MOST_TILES, *kind = mask + MOST_TILES;

	for (uint16_t i = 0; i < t.columns * t.rows; i++) {
		uint8_t &v = level[i];
		uint8_t fades = mask[i] ? 30 + clarity / 5 : 12 - clarity / 14;
		v = v > 1 + v / fades ? v - 1 - v / fades : 0;
		uint32_t chance = random(1024);
		if (v < (mask[i] ? 130 : 60) && chance < (mask[i] ? 90 + clarity * 2 : 4)) {
			v = (mask[i] ? 160 + clarity / 4 : 90 - clarity / 3) + random(70);
			kind[i] = random(CHARACTERS);
		} else if (chance > 1008) {
			kind[i] = random(CHARACTERS);
		}
	}

	for (uint8_t c = 0; c < t.columns; c++) {
		int16_t &at = surface[d * COLUMNS + c], &speed = rising[d * COLUMNS + c];	// In 1/16 tile
		if (speed == 0 || at >= t.rows * 16) {
			at = speed == 0 ? (int16_t)random(t.rows * 32) - t.rows * 16 : -(int16_t)random(t.rows * 12);
			speed = 3 + random(8);
		}
		int16_t before = at >> 4;
		at += speed;
		int16_t row = at >> 4;
		if (row != before && row >= 0 && row < t.rows) {
			level[row * t.columns + c] = mask[row * t.columns + c] ? 255 : 255 - clarity * 3 / 2;
			kind[row * t.columns + c] = random(CHARACTERS);
		}
	}
}

// Now and then a lamp is decided on again: on or off, by chance. And something scans all displays.
void LiveClock::stepConsole(uint8_t d) {
	const Tiles &t = consoleTiles;
	const uint16_t all = t.columns * t.rows;
	uint8_t *level = lightOf(d), *mask = level + MOST_TILES, *on = mask + MOST_TILES;

	uint8_t decide = 26 + (morph[d] > 0 ? clarity : 0);
	for (uint8_t n = 0; n < decide; n++) {
		uint16_t i = random(all);
		on[i] = random(100) < (mask[i] ? 86u + clarity / 7 : 15u - clarity / 8);
	}
	for (uint16_t i = 0; i < all; i++) {
		level[i] = on[i] ? 255 : level[i] * 5 / 8;
	}
	int16_t scan = (int16_t)(frame % 260) - d * t.columns;
	if (scan >= 0 && scan < t.columns) {
		for (uint8_t row = 0; row < t.rows; row++) {
			if (random(3 + clarity / 8) == 0) {
				level[row * t.columns + scan] = 255;
			}
		}
	}
}

// A panel full of flashing LEDs, the kind with a chip inside that makes it blink. No two chips are equally
// fast, so they drift apart and what they show together never comes back. Those in the digit are on for more
// of each blink.
void LiveClock::stepBlinkers(uint8_t d) {
	const Tiles &t = blinkerTiles;
	uint8_t *level = lightOf(d), *mask = level + MOST_TILES;
	const uint8_t in = 212 + clarity * 2 / 5, out = 58 - clarity / 2;
	for (uint16_t i = 0; i < t.columns * t.rows; i++) {
		uint32_t chip = (i + d * 431 + 1) * 2654435761u;
		chip ^= chip >> 15;
		uint16_t pace = 120 + (chip & 127);		// A blink takes 0.7 to 1.4 seconds
		uint8_t at = (frame * (uint32_t)pace >> 4) + (chip >> 8);
		level[i] = at < (mask[i] ? in : out) ? 255 : level[i] / 2;
	}
}

// How much of an LED's light there is on each pixel around it, of 16
static const uint8_t blinker[8][9] = {
	{ 1, 1, 2, 3, 3, 3, 2, 1, 1 }, { 1, 3, 8, 12, 13, 12, 8, 3, 1 }, { 2, 8, 14, 16, 16, 15, 13, 8, 2 },
	{ 3, 12, 16, 16, 16, 16, 14, 12, 3 }, { 3, 12, 16, 16, 16, 15, 14, 12, 3 }, { 2, 8, 13, 15, 15, 14, 13, 8, 2 },
	{ 1, 3, 8, 12, 12, 12, 8, 3, 1 }, { 1, 1, 2, 3, 3, 3, 2, 1, 1 },
};

// All displays are one panel, with red LEDs around it that don't blink
void LiveClock::drawBlinker(uint8_t d, uint8_t column, uint8_t row, uint8_t state, uint16_t *pixels) {
	const Tiles &t = blinkerTiles;
	bool edge = row == 0 || row == t.rows - 1 || (d == 0 && column == 0) || (d == DISPLAYS - 1 && column == t.columns - 1);
	const uint16_t *ramp = colors + (edge ? 128 : 0);
	uint8_t bright = edge ? 112 : 29 + state * 14;		// Off, it still catches some light
	for (uint8_t y = 0; y < t.height; y++) {
		for (uint8_t x = 0; x < t.width; x++) {
			*pixels++ = ramp[blinker[y][x] * bright >> 4];
		}
	}
}

void LiveClock::drawCharacter(uint8_t state, uint16_t *pixels) {
	const Tiles &t = codeTiles;
	uint16_t ink = colors[(state & 7) * 255 / 7];
	const uint8_t *character = characters[state >> 3];
	for (uint8_t y = 0; y < t.height; y++) {
		uint8_t bits = y < 7 ? character[y] : 0;
		for (uint8_t x = 0; x < t.width; x++) {
			*pixels++ = bits >> (4 - x) & 1 && x < 5 ? ink : colors[0];
		}
	}
}

// How much of a lamp's light there is on each pixel around it, of 16: a round one and a square one
static const uint8_t lamps[2][8][8] = {
	{ { 0, 0, 1, 1, 1, 1, 0, 0 }, { 0, 2, 9, 12, 12, 9, 2, 0 }, { 1, 9, 15, 16, 16, 14, 9, 1 }, { 1, 12, 16, 16, 16, 15, 12, 1 },
	  { 1, 12, 16, 16, 15, 14, 11, 1 }, { 1, 9, 14, 15, 14, 12, 8, 1 }, { 0, 2, 9, 12, 11, 8, 2, 0 }, { 0, 0, 1, 1, 1, 1, 0, 0 } },
	{ { 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 1, 1, 1, 1, 1, 1, 0 }, { 1, 13, 15, 15, 15, 15, 13, 1 }, { 1, 14, 16, 16, 16, 16, 14, 1 },
	  { 1, 14, 16, 16, 16, 15, 13, 1 }, { 1, 12, 13, 14, 13, 13, 11, 1 }, { 0, 1, 1, 1, 1, 1, 1, 0 }, { 0, 0, 0, 0, 0, 0, 0, 0 } },
};

// The panel is made of modules of 4 x 5 lamps, each with its own colour and shape of lamp
void LiveClock::drawLamp(uint8_t d, uint8_t column, uint8_t row, uint8_t state, uint16_t *pixels) {
	uint32_t module = (d * 4 + column / 4) * 6 + row / 5 + 1;
	module = (module * 2654435761u) >> 20;
	const uint8_t (*lamp)[8] = lamps[module >> 3 & 1];
	const uint16_t *ramp = colors + (module % 7 < 3 ? 0 : module % 7 < 5 ? 64 : module % 7 == 5 ? 128 : 192);
	uint8_t bright = 7 + state * 8;		// Off, it still shows
	for (uint8_t y = 0; y < 8; y++) {
		for (uint8_t x = 0; x < 8; x++) {
			bool seam = (x == 0 && column % 4 == 0) || (y == 0 && row % 5 == 0);
			*pixels++ = seam ? colors[8] : ramp[lamp[y][x] * bright >> 4];
		}
	}
}

void LiveClock::renderTiles(uint8_t d, int16_t bottom, Push push, void *context) {
	const Tiles &t = tilesOf();
	const uint8_t *level = lightOf(d), *kind = level + 2 * MOST_TILES;
	uint8_t *old = shown + (size_t)d * COLUMNS * ROWS;
	uint16_t pixels[WIDTH];		// More than a tile
	bool all = stale[d];
	stale[d] = false;

	if (all) {
		for (uint16_t &p : pixels) {
			p = colors[0];
		}
		for (int16_t y = 0; y < bottom; y++) {
			int16_t left = t.x(0, y / t.height), right = left + t.columns * t.width;
			push(context, 0, y, left, 1, pixels);
			push(context, right, y, WIDTH - right, 1, pixels);
		}
	}
	for (uint8_t row = 0; row < t.rows && row * t.height < bottom; row++) {
		int16_t h = bottom - row * t.height;
		h = h < t.height ? h : t.height;
		for (uint8_t column = 0; column < t.columns; column++) {
			uint16_t i = row * t.columns + column;
			uint8_t state = level[i] >> 5;
			if (style == CODE && state > 0) {
				state |= kind[i] << 3;
			}
			if (!all && state == old[i]) {
				continue;
			}
			old[i] = state;
			if (style == CODE) {
				drawCharacter(state, pixels);
			} else if (style == SUPERCOMPUTER) {
				drawBlinker(d, column, row, state, pixels);
			} else {
				drawLamp(d, column, row, state, pixels);
			}
			push(context, t.x(column, row), row * t.height, t.width, h, pixels);
		}
	}
}

// What the colours are for: the sky from high to low, clouds, the string, the light on a balloon, the ink of
// the digits by how light it is, and the balloons by colour and how light they are
static const uint8_t SKY = 0, SKIES = 16, CLOUD = 16, STRING = 20, SHINE = 21, INK = 24, INKS = 24, RUBBER = 48, SHADES = 26;
static const uint8_t rubber[8][3] = { { 226, 30, 44 }, { 240, 110, 16 }, { 20, 160, 74 }, { 20, 110, 226 }, { 128, 54, 206 },
	{ 232, 48, 140 }, { 0, 150, 168 }, { 196, 134, 0 } };

void LiveClock::setBalloonColors() {
	auto color = [](int16_t r, int16_t g, int16_t b) -> uint16_t {
		return (r > 255 ? 31 : r >> 3) << 11 | (g > 255 ? 63 : g >> 2) << 5 | (b > 255 ? 31 : b >> 3);
	};
	for (uint8_t i = 0; i < SKIES; i++) {
		colors[SKY + i] = color(86 + i * 8, 172 + i * 4, 236 + i);
	}
	for (uint8_t i = 0; i < 4; i++) {
		colors[CLOUD + i] = color(226 + i * 9, 238 + i * 5, 250 + i);
	}
	colors[STRING] = color(250, 250, 250);
	colors[SHINE] = color(255, 255, 255);
	colors[22] = colors[23] = 0;
	for (uint8_t i = 0; i < INKS; i++) {
		colors[INK + i] = color(168 + i * 4, 168 + i * 4, 176 + i * 4);
	}
	for (uint8_t c = 0; c < 8; c++) {
		for (int16_t i = 0; i < SHADES; i++) {
			int16_t parts[3];
			for (uint8_t k = 0; k < 3; k++) {
				int16_t v = rubber[c][k];		// Up to 16 from dark to its colour, then to almost white
				parts[k] = i <= 16 ? v * (80 + i * 11) >> 8 : v + (255 - v) * (i - 16) / 13;
			}
			colors[RUBBER + c * SHADES + i] = color(parts[0], parts[1], parts[2]);
		}
	}
}

static int32_t root(int32_t v) {
	int32_t r = 0;
	for (int32_t bit = 1 << 14; bit > 0; bit >>= 1) {
		if ((r + bit) * (r + bit) <= v) {
			r += bit;
		}
	}
	return r;
}

// Two of the colours, that are high byte first
uint16_t LiveClock::blend(uint16_t a, uint16_t b, uint8_t eighths) const {
	a = a >> 8 | a << 8;
	b = b >> 8 | b << 8;
	uint32_t x = (a | (uint32_t)a << 16) & 0x07e0f81f, y = (b | (uint32_t)b << 16) & 0x07e0f81f;
	uint32_t m = ((x * (8 - eighths) + y * eighths) >> 3) & 0x07e0f81f;
	uint16_t v = m | m >> 16;
	return v >> 8 | v << 8;
}

// Pixels from from to to, in 1/8 pixel, so its ends move smoothly. first and last keep what's been drawn on.
void LiveClock::fillRun(uint16_t *pixels, int16_t from, int16_t to, uint16_t color, uint8_t &first, uint8_t &last) const {
	from = from < 0 ? 0 : from;
	to = to > WIDTH * 8 ? WIDTH * 8 : to;
	if (to <= from) {
		return;
	}
	int16_t a = from >> 3, b = (to - 1) >> 3;
	first = a < first ? a : first;
	last = b + 1 > last ? b + 1 : last;
	if (a == b) {
		pixels[a] = blend(pixels[a], color, to - from);
		return;
	}
	pixels[a] = blend(pixels[a], color, 8 - (from & 7));
	for (int16_t x = a + 1; x < b; x++) {
		pixels[x] = color;
	}
	pixels[b] = blend(pixels[b], color, ((to - 1) & 7) + 1);
}

static const int16_t BALLOON_WIDE = 53 * 8, BALLOON_HIGH = 64 * 8, BALLOON_Y = 92 * 8;

// Where a display's balloon is: in a breeze that goes from display to display, or still on its way there.
// The clearer it has to be, the less it sways.
LiveClock::Balloon LiveClock::balloonOf(uint8_t d, bool popped) const {
	uint8_t wind = 256 - d * 26, at = frame << 1;
	int32_t calm = 130 - clarity;
	int32_t gust = wave(at + wind) * 5 + wave((uint8_t)(frame * 5) + wind * 2) * 2;
	Balloon b;
	b.x = WIDTH * 4 + gust * calm / 5200;
	b.y = BALLOON_Y + wave((uint8_t)(frame + (frame >> 1)) + d * 47) * calm / 2100;
	b.lean = (wave(at + wind - 34) * 3 + wave((uint8_t)(frame * 5) + wind * 2 - 40)) * calm / 4200;
	if (!popped && flip[d] < POP_FRAMES) {
		static const int8_t ways[8][2] = { { -4, 0 }, { 4, 0 }, { 0, -4 }, { 0, 4 }, { -3, -3 }, { 3, -3 }, { -3, 3 }, { 3, 3 } };
		int32_t left = flip[d] < POP_ENTERS ? 14 : POP_FRAMES - flip[d];		// Of 14
		int32_t far = left * left * left * 1720 / (14 * 14 * 14);			// In 1/8 pixel, slower as it gets there
		far -= left < 6 ? wave(left * 21) / 9 : 0;		// A little too far, and back
		b.x += ways[cameFrom[d]][0] * far / 4;
		b.y += ways[cameFrom[d]][1] * far * 5 / 16;
		b.lean += ways[cameFrom[d]][0] * left * left / 3;	// Its string drags behind
	}
	return b;
}

// Everything on one row of pixels. from and to: the part of it that isn't sky.
void LiveClock::balloonRow(uint8_t d, int16_t y, uint16_t *pixels, uint8_t &from, uint8_t &to) {
	uint8_t none = 0, all = WIDTH;
	uint16_t sky = colors[SKY + y * SKIES / HEIGHT], next = colors[SKY + (y * SKIES / HEIGHT + 1 < SKIES ? y * SKIES / HEIGHT + 1 : SKIES - 1)];
	uint8_t part = (y * SKIES % HEIGHT) >> 5;
	sky = blend(sky, next, part);
	for (int16_t x = 0; x < WIDTH; x++) {
		pixels[x] = sky;
	}
	// Clouds, past all displays: x, y and radius of what they're made of
	static const int16_t clouds[][3] = { { 60, 214, 20 }, { 86, 206, 26 }, { 116, 216, 18 }, { 250, 40, 16 }, { 274, 32, 21 }, { 300, 41, 15 },
		{ 404, 222, 22 }, { 434, 210, 28 }, { 468, 220, 22 }, { 566, 52, 15 }, { 590, 44, 20 }, { 616, 54, 14 }, { 700, 210, 20 }, { 728, 200, 26 },
		{ 760, 212, 20 }, { 20, 30, 13 }, { 40, 24, 17 }, { 62, 32, 12 } };
	for (const int16_t (&c)[3] : clouds) {
		int32_t dy = y - c[1], x = c[0] - d * WIDTH, most = c[2] * c[2] - dy * dy;
		if (most > 0 && y < c[1] + c[2] / 2 && x > -40 && x < WIDTH + 40) {
			int32_t half = root(most * 64);
			fillRun(pixels, x * 8 - half, x * 8 + half, colors[CLOUD + (dy < -c[2] / 2 ? 3 : dy < 0 ? 2 : dy < c[2] / 4 ? 1 : 0)], all, none);
		}
	}

	from = WIDTH;
	to = 0;
	if (shapes[d] != ' ' && shapes[d] != NONE) {
		bool old = flip[d] == 0;		// Just before it pops, it's stretched
		Balloon b = balloonOf(d, old);
		if (old || flip[d] >= POP_ENTERS) {
			int16_t wide = BALLOON_WIDE, high = BALLOON_HIGH;
			char glyph = old ? flipFrom[d] : shapes[d];
			uint8_t hue = old ? hueFrom[d] : hues[d];
			if (old) {
				wide += 40;
				high += 32;
			}
			int32_t dy = y * 8 + 4 - b.y, middle = b.x - dy * b.lean / 256;
			const uint16_t *shades = colors + RUBBER + hue * SHADES;

			// Its string, from the knot down to where it's held
			int32_t under = dy - high - 40;
			if (under > 0) {
				int32_t length = HEIGHT * 8 - b.y - high - 40, knot = b.x - (int32_t)(high + 40) * b.lean / 256;
				length = length < 8 ? 8 : length;
				int32_t end = WIDTH * 4 + (b.x - WIDTH * 4) / 2;
				int32_t x = knot + (end - knot) * under / length + wave((uint8_t)(under / 6 - (frame << 2) + d * 40)) * (under < 160 ? under : 160) / 1500;
				fillRun(pixels, x - 6, x + 6, colors[STRING], from, to);
			} else if (dy > high - 6) {		// The knot
				int32_t half = 14 + (dy - high + 6) * 3 / 4;
				fillRun(pixels, middle - half, middle + half, shades[9], from, to);
			}

			if (dy > -high && dy < high) {
				int32_t t = dy * 256 / high;		// -256 to 256
				int32_t half = wide * root(65536 - t * t) / 256;
				if (t > 0) {		// Narrower to the knot
					half -= half * t / 256 * t / 256 * 5 / 32;
				}
				int32_t left = middle - half, right = middle + half;
				uint8_t first = WIDTH, last = 0;
				fillRun(pixels, left, right, shades[8], first, last);
				from = first < from ? first : from;
				to = last > to ? last : to;

				// Lighter towards the light at the top left, darker away from it, and light coming back at its edge
				int32_t across = dy + 200, base = across * across >> 9;
				for (int16_t x = first + 1; x < last - 1; x++) {
					int32_t dx = x * 8 + 4 - middle, a = dx + 150;
					int32_t shade = 20 - ((base + (a * a >> 9)) * 15 >> 10);
					int32_t rim = right - x * 8;
					if (rim < 48 && dy > -100) {
						shade += (48 - rim) >> 4;
					}
					shade = shade < 3 ? 3 : shade > SHADES - 1 ? SHADES - 1 : shade;
					pixels[x] = shades[shade];
				}

				// The digit, stretched with it
				int32_t row = 119 + dy * 110 / high;
				const uint8_t *runs = row >= 0 && row < 256 ? cardRow(glyph, row) : nullptr;
				if (runs != nullptr) {
					int32_t light = INKS - 1 - ((base + (dy > 0 ? 40 : 0)) * 9 >> 9);
					light += clarity / 12;
					uint16_t ink = colors[INK + (light < 6 ? 6 : light > INKS - 1 ? INKS - 1 : light)];
					uint16_t under = shades[4];
					for (uint8_t pass = 0; pass < 2; pass++) {
						const uint8_t *run = runs + 1;
						for (uint8_t n = *runs; n > 0; n--, run += 2) {
							int32_t l = middle + (run[0] - 67) * wide / 64, r = middle + (run[1] - 67) * wide / 64;
							if (pass == 0) {
								fillRun(pixels, l - 10, r + 14, under, from, to);
							} else {
								fillRun(pixels, l, r, ink, from, to);
							}
						}
					}
				}

				// The window in it
				int32_t up = dy + high * 5 / 8, tall = 88;
				if (up > -tall && up < tall) {
					int32_t s = 34 * root(tall * tall - up * up) / tall, x = middle - wide * 7 / 16 - up / 2;
					for (int16_t i = (x - s) / 8; i <= (x + s) / 8; i++) {
						if (i > first && i < last - 1) {
							pixels[i] = blend(pixels[i], colors[SHINE], 5);
						}
					}
				}
			}
		}
	}

	// What's left of the last one: shreds that fly apart and fall
	if (flip[d] > 0 && flip[d] < POP_ENDS + 3 && flipFrom[d] != NONE && flipFrom[d] != ' ') {
		int32_t t = flip[d];
		Balloon b = balloonOf(d, true);
		const uint16_t *shades = colors + RUBBER + hueFrom[d] * SHADES;
		for (uint8_t i = 0; i < 18; i++) {
			uint8_t angle = i * 14 + (i * 37 + d * 11) % 13;
			int32_t speed = 38 + (i * 53 + hueFrom[d] * 17) % 40, out = 90 + (i * 71) % 200 + speed * t - t * t * 2;
			int32_t x = b.x + wave(angle + 64) * out / 256, py = b.y + wave(angle) * out * 5 / 1024 + t * t * 9;
			int32_t tall = (90 + (i * 29) % 60) * (POP_ENDS + 3 - t) / (POP_ENDS + 2), dy = y * 8 + 4 - py;
			if (dy > -tall && dy < tall) {
				int32_t half = (tall - (dy < 0 ? -dy : dy)) * (24 + (i * 7) % 20) / 64;
				x += dy * ((int32_t)((i * 31 + t * 9) % 64) - 32) / 40;
				fillRun(pixels, x - half, x + half, shades[8 + (i * 5) % 12], from, to);
			}
		}
	}
}

void LiveClock::renderBalloon(uint8_t d, int16_t bottom, Push push, void *context) {
	uint8_t *was = shown + (size_t)d * COLUMNS * ROWS;		// For each row: from where to where there was something
	bool all = stale[d];
	stale[d] = false;
	uint16_t pixels[WIDTH];
	for (int16_t y = 0; y < HEIGHT; y++) {
		uint8_t from, to;
		balloonRow(d, y, pixels, from, to);
		uint8_t l = from < was[y * 2] ? from : was[y * 2], r = to > was[y * 2 + 1] ? to : was[y * 2 + 1];
		if (all) {
			l = 0;
			r = WIDTH;
		}
		was[y * 2] = from;
		was[y * 2 + 1] = to;
		if (r > l && y < bottom) {
			push(context, l, y, r - l, 1, pixels + l);
		}
	}
}

// The glow by how light it is, and from NEONS on the light of the room: a little blue, next to it
static const uint8_t NEONS = 192, ROOMS = 64;
void LiveClock::setNixieColors() {
	static const uint8_t neon[][4] = { { 0, 0, 0, 0 }, { 14, 22, 4, 1 }, { 40, 72, 15, 3 }, { 78, 146, 34, 5 }, { 114, 222, 64, 10 },
		{ 146, 255, 104, 28 }, { 172, 255, 150, 66 }, { 191, 255, 202, 134 } };
	uint8_t s = 0;
	for (int16_t i = 0; i < NEONS; i++) {
		if (i > neon[s + 1][0]) {
			s++;
		}
		int16_t span = neon[s + 1][0] - neon[s][0], at = i - neon[s][0], rgb[3];
		for (uint8_t c = 0; c < 3; c++) {
			rgb[c] = neon[s][c + 1] + (neon[s + 1][c + 1] - neon[s][c + 1]) * at / span;
		}
		colors[i] = (rgb[0] >> 3) << 11 | (rgb[1] >> 2) << 5 | rgb[2] >> 3;
	}
	for (int16_t i = 0; i < ROOMS; i++) {
		colors[NEONS + i] = (i * 224 / 63 >> 3) << 11 | (i * 236 / 63 >> 2) << 5 | i * 255 / 63 >> 3;
	}
}

void LiveClock::beginNixie() {
	// Neon glows in a skin around the wire, brightest at it. Then a haze, from the glass and the eye.
	int32_t haze = 62 << 8;
	for (int32_t i = 0; i < 256; i++) {
		int32_t v = haze >> 8;
		if (i > 8) {
			haze -= haze / 27;
		}
		if (i < 26) {
			int32_t in = 26 * 26 - i * i;		// About a bell
			v += in * in / 3500;
		}
		glow[i] = i > 104 ? 0 : v > NEONS - 1 ? NEONS - 1 : v < 2 ? 0 : v;
	}
	for (int32_t i = 0; i < 232; i++) {
		reach[i] = 5200 / (i * 5 + 21);		// By the square of how far, in 256 pixels
	}
	// Near its sides the glass mirrors the digit, squeezed into a few pixels
	for (int16_t x = 0; x < WIDTH; x++) {
		int16_t in = (x < 67 ? x : 134 - x) - 9;
		bent[x] = in < 0 || in > 10 ? -1 : x < 67 ? 30 + in * 8 : 104 - in * 8;
	}
}

int16_t LiveClock::wireX(uint8_t x) const {
	return style == NIXIE_BARE ? 67 * 4 + (x - 67) * 9 / 2 : x * 4;
}

int16_t LiveClock::wireY(uint8_t y) const {
	return style == NIXIE_BARE ? 128 * 4 + (y - 134) * 17 / 4 : y * 4;
}

// How far every cell is from the wire of a display's digit, and where the wires are of some that aren't lit
void LiveClock::bendWire(uint8_t d, char glyph) {
	masked[d] = true;
	uint8_t *wire = wireOf(d), *unlit = unlitOf(d);
	for (int16_t i = 0; i < WIRE_CELLS; i++) {
		wire[i] = 255;
	}
	for (int16_t i = 0; isNixie() && i < WIRE_CELLS / 4; i++) {
		unlit[i] = 0;
	}

	const uint8_t (*points)[2] = livePoints(glyph);
	for (uint8_t p = 0; points != nullptr && p < LIVE_POINTS; p++) {
		uint8_t next = p + 1 < LIVE_POINTS ? p + 1 : p;
		int16_t dx = points[next][0] - points[p][0], dy = points[next][1] - points[p][1];
		if ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) > 14) {
			dx = dy = 0;
		}
		// Close to the wire from many points on it, further away from a few
		for (uint8_t part = 0; part < 4; part++) {
			int16_t x = wireX(points[p][0]), y = wireY(points[p][1]), reach = part == 0 ? 13 : 4;
			x += (wireX(points[p][0] + dx) - x) * part / 4;
			y += (wireY(points[p][1] + dy) - y) * part / 4;
			int16_t column = x / 8, row = y / 8;
			for (int16_t r = row - reach < 0 ? 0 : row - reach; r <= row + reach && r < WIRE_ROWS; r++) {
				int32_t ry = r * 8 - y;
				uint8_t *cell = wire + r * WIRE_COLUMNS;
				for (int16_t c = column - reach < 0 ? 0 : column - reach; c <= column + reach && c < WIRE_COLUMNS; c++) {
					int32_t rx = c * 8 - x, away = rx * rx + ry * ry;
					if (away < (int32_t)cell[c] * cell[c]) {
						cell[c] = root(away);
					}
				}
			}
		}
	}

	if (glyph == ':') {		// Its dots are rings: fill them
		for (int16_t i = 0; i < WIRE_CELLS; i++) {
			wire[i] = wire[i] == 255 ? 255 : wire[i] > 10 ? wire[i] - 10 : 0;
		}
	}

	if (!isNixie()) {
		return;
	}

	// The others of the stack: 1 for one behind it, a little smaller, and 2 for one in front
	static const char stack[] = { '8', '3', '6', '0', '5', '2' };
	for (uint8_t n = 0; n < 3; n++) {
		char other = stack[(d + n * 2) % 6];
		points = livePoints(other == glyph ? '9' : other);
		int16_t size = n == 0 ? 247 : n == 1 ? 241 : 262;
		for (uint8_t p = 0; p + 1 < LIVE_POINTS; p++) {
			int16_t dx = points[p + 1][0] - points[p][0], dy = points[p + 1][1] - points[p][1];
			if ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) > 14) {
				continue;
			}
			for (uint8_t part = 0; part < 4; part++) {
				int32_t x = wireX(points[p][0]), y = wireY(points[p][1]);
				x += (wireX(points[p][0] + dx) - x) * part / 4;
				y += (wireY(points[p][1] + dy) - y) * part / 4;
				x = 67 * 4 + (x - 67 * 4) * size / 256;
				y = 132 * 4 + (y - 132 * 4) * size / 256;
				int32_t i = y / 8 * WIRE_COLUMNS + x / 8;
				unlit[i >> 2] |= (n == 2 ? 2 : 1) << ((i & 3) * 2);
			}
		}
	}
}

// How brightly the wire burns around a corner of the tiles. Slow waves run along it and across all tubes, so
// that some parts are warming up while others cool down.
uint8_t LiveClock::burning(uint8_t d, uint8_t column, uint8_t row) const {
	uint8_t breath = (frame >> 1) + d * 73;
	uint8_t rising = frame + (frame >> 2) - row * 23 + d * 41;
	uint8_t drifting = (frame >> 1) + (frame >> 2) + column * 37 + row * 11 + d * 113;
	int32_t v = wave(breath) * 3 + wave(rising) * 7 + wave(drifting) * 6;		// Up to 4096 either way
	v = 208 + clarity / 5 + v * (140 - clarity) / (4096 * 2);		// 138 to 255, narrower if it has to be clear
	v = v < 0 ? 0 : v > 255 ? 255 : v;
	return v * burns[d] >> 8;
}

// How much light falls on a corner of the tiles from all of the digit, each part as bright as it burns there
uint8_t LiveClock::falling(uint8_t d, uint8_t column, uint8_t row) const {
	const uint8_t (*points)[2] = livePoints(flip[d] < NIXIE_OUT ? flipFrom[d] : shapes[d]);
	if (points == nullptr) {
		return 0;
	}
	const uint8_t *corners = light + (size_t)DISPLAYS * WIRE_CELLS * 5 / 4 + (size_t)d * CORNERS;
	uint32_t sum = 0;
	for (uint8_t p = 2; p < LIVE_POINTS; p += 5) {
		int16_t x = wireX(points[p][0]) / 4, y = wireY(points[p][1]) / 4;
		int32_t dx = x - column * TILE_WIDE, dy = y - row * TILE_HIGH, away = (dx * dx + dy * dy) >> 8;
		sum += reach[away > 231 ? 231 : away] * corners[(y + 8) / TILE_HIGH * 10 + (x + 7) / TILE_WIDE];
	}
	sum >>= 11;
	return sum > 255 ? 255 : sum;
}

void LiveClock::renderNixie(uint8_t d, int16_t bottom, Push push, void *context) {
	if (!masked[d]) {
		bendWire(d, flip[d] < NIXIE_OUT ? flipFrom[d] : shapes[d]);
		stale[d] = true;
	}
	if (!stale[d] && flip[d] >= NIXIE_FRAMES && burns[d] > 250 && ((frame >> 1) + d / 2) % 2 == 0) {
		return;		// It changes so slowly that every other turn will do
	}
	const uint8_t *wire = wireOf(d), *unlit = unlitOf(d);
	uint8_t *corners = cornersOf(d), *falls = fallsOf(d);
	bool all = stale[d], changed[CORNERS];
	stale[d] = false;
	for (uint8_t i = 0; i < CORNERS; i++) {
		uint8_t v = burning(d, i % 10, i / 10);
		int16_t change = v - corners[i];
		changed[i] = all || change > 5 || change < -5;
		if (changed[i]) {
			corners[i] = v;
		}
	}
	for (uint8_t i = 0; i < CORNERS; i++) {
		uint8_t v = falling(d, i % 10, i / 10);
		int16_t change = v - falls[i];
		if (all || change > 9 || change < -9) {
			falls[i] = v;
			changed[i] = true;
		}
	}

	// Dark colours are far apart on these displays: neighbouring pixels take turns to be in between
	static const uint8_t dither[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	static const uint8_t square[16] = { 0, 1, 5, 10, 18, 28, 41, 56, 73, 92, 114, 137, 164, 192, 223, 255 };
	const int32_t full = TILE_WIDE * TILE_HIGH;
	uint16_t pixels[TILE_WIDE * TILE_HIGH];
	for (uint8_t row = 0; row < 15 && row * TILE_HIGH < bottom; row++) {
		for (uint8_t column = 0; column < 9; column++) {
			uint8_t k = row * 10 + column;
			if (!changed[k] && !changed[k + 1] && !changed[k + 10] && !changed[k + 11]) {
				continue;
			}
			uint16_t *out = pixels;
			for (int16_t j = 0; j < TILE_HIGH; j++) {
				int16_t y = row * TILE_HIGH + j, r = y >> 1, below = (y & 1) && r + 1 < WIRE_ROWS ? WIRE_COLUMNS : 0;
				int32_t left = corners[k] * (TILE_HIGH - j) + corners[k + 10] * j, right = corners[k + 1] * (TILE_HIGH - j) + corners[k + 11] * j;
				int32_t burn = left * TILE_WIDE, more = right - left;		// 0 to 255 * full
				left = falls[k] * (TILE_HIGH - j) + falls[k + 10] * j;
				right = falls[k + 1] * (TILE_HIGH - j) + falls[k + 11] * j;
				int32_t fall = left * TILE_WIDE, further = right - left;
				const uint8_t *tube = tubePixels + y * WIDTH + column * TILE_WIDE, *net = tubeMesh + y % MESH_ROWS * WIDTH + column * TILE_WIDE;
				bool bare = style == NIXIE_BARE, stack = bare ? y > 36 && y < 221 : y > 46 && y < 217;
				const uint8_t *innards = innardsPixels + y * INNARDS_WIDTH, *flat = flatMesh + y % MESH_ROWS * FLAT_COLUMNS;

				for (int16_t i = 0; i < TILE_WIDE; i++, burn += more, fall += further) {
					int16_t x = column * TILE_WIDE + i, c = x >> 1, beside = x & 1 && c + 1 < WIRE_COLUMNS ? 1 : 0;
					int32_t at = r * WIRE_COLUMNS + c, lit = fall / full;
					uint8_t away = (wire[at] + wire[at + beside] + wire[at + below] + wire[at + beside + below] + 2) >> 2;
					int32_t v = glow[away] * burn / full;		// Of 255 * NEONS, as is everything it lights
					uint8_t metal = bare ? innards[x < INNARDS_WIDTH ? x : WIDTH - 1 - x] : tube[i];
					int32_t room = square[metal >> 4] << 4, back = square[metal & 15], through = net[i];
					if (bare) {
						room = room * (190 - x) >> 8;		// The window is on the left
						through = x > 8 && x < WIDTH - 9 ? flat[x % FLAT_COLUMNS] : 255;
					}

					if (stack) {
						// Bare wire, behind the glow or before it
						uint8_t rear = 0, front = 0;
						const int32_t cells[4] = { at, at + beside, at + below, at + beside + below };
						for (int32_t cell : cells) {
							uint8_t u = unlit[cell >> 2] >> ((cell & 3) * 2);
							rear += u & 1;
							front += u >> 1 & 1;
						}
						if (front > 0) {
							v = v * (12 - front) / 12;		// It hides some: it's thin
							room += front * (bare ? 70 : 52);
							back += front * (bare ? 26 : 17);
						}
						room += rear * 26;
						back += rear * (bare ? 15 : 9);
						v += back * lit * 3 / 4;
						v = v * (through + (away < 24 ? (255 - through) * (34 - away) / 48 : 0)) >> 8;		// It shines around the mesh
						room += (255 - through) >> 2;
						if (bent[x] >= 0 && !bare) {
							v += glow[wire[r * WIRE_COLUMNS + (bent[x] >> 1)]] * lit / 3;
						}
					} else {
						v += back * lit * 3 / 4;
					}
					room = room * (150 - clarity) / 150;

					uint8_t turn = dither[y & 3][x & 3];
					v = (v + turn * 60) >> 8;
					room = (room + turn * 4) >> 6;
					uint16_t a = colors[v > NEONS - 1 ? NEONS - 1 : v], b = colors[NEONS + (room > ROOMS - 1 ? ROOMS - 1 : room)];
					a = a << 8 | a >> 8;
					b = b << 8 | b >> 8;
					uint16_t red = (a >> 11) + (b >> 11), green = (a >> 5 & 63) + (b >> 5 & 63), blue = (a & 31) + (b & 31);
					a = (red > 31 ? 31 : red) << 11 | (green > 63 ? 63 : green) << 5 | (blue > 31 ? 31 : blue);
					*out++ = a << 8 | a >> 8;
				}
			}
			int16_t y = row * TILE_HIGH, h = bottom - y < TILE_HIGH ? bottom - y : TILE_HIGH;
			push(context, column * TILE_WIDE, y, TILE_WIDE, h, pixels);
		}
	}
}

void LiveClock::newMote(Mote &m, bool anywhere) {
	const int16_t all = DISPLAYS * WIDTH;
	m.phase = random(256);
	m.speed = random(256);
	m.x = random(all) * UNIT;
	m.y = (anywhere ? (int16_t)random(HEIGHT) : -(int16_t)random(40)) * UNIT;
	if (style == AURORA && !anywhere) {		// Blown in from the left
		m.x = -(int16_t)random(200) * UNIT;
		m.y = (12 + random(HEIGHT - 40)) * UNIT;
	} else if (style == FIRE && !anywhere) {	// From the digits, or the ground under them
		m.y = (60 + random(HEIGHT - 60)) * UNIT;
	}
}

// What moves behind the digits
void LiveClock::moveMotes() {
	const int16_t all = DISPLAYS * WIDTH * UNIT;
	for (uint8_t i = 0; i < looks[style].motes; i++) {
		Mote &m = motes[i];
		m.phase += 2;
		switch (style) {
			case AURORA:	// Sparks on the wind
				m.x += 30 + (m.speed >> 2);
				addPast(m.x, m.y + wave(m.phase) * 2, 34);
				if (m.x > all) {
					newMote(m, false);
				}
				break;
			case FIRE:		// Embers go up and out
				m.y -= 60 + (m.speed >> 1);
				m.x += wave(m.phase * 3) / 6;
				addPast(m.x, m.y, 120);
				if (m.y < 0 || random(40) == 0) {
					newMote(m, false);
				}
				break;
			case STARS:		// The sky turns, the bright ones a little faster
				m.x -= 1 + (m.speed >> 6);
				if (m.x < 0) {
					m.x += all - 1;
				}
				addPast(m.x, m.y, 14 + (m.speed >> 3) + (wave(m.phase) >> 5));
				break;
			case RAIN: {
				int16_t falls = 7 * UNIT + m.speed;
				for (uint8_t part = 0; part < 4; part++) {
					addPast(m.x, m.y - part * 3 * UNIT, 120 - part * 26);
				}
				m.y += falls;
				bool landed = m.y > (HEIGHT - 8) * UNIT;
				if (!landed && m.y > 0 && m.x >= 0 && m.x < all) {
					// On a digit: what's bright there
					uint8_t d = m.x / (WIDTH * UNIT);
					int16_t column = (m.x - d * WIDTH * UNIT) / (CELL * UNIT), row = m.y / (CELL * UNIT);
					landed = glyphs[d] != NONE && row < ROWS && lightOf(d)[row * COLUMNS + column] > 150 && random(3) == 0;
				}
				if (landed) {		// A splash
					for (int8_t side = -1; side <= 1; side += 2) {
						addPast(m.x + side * 4 * UNIT, m.y - 5 * UNIT, 90);
						addPast(m.x + side * 8 * UNIT, m.y - 8 * UNIT, 70);
						addPast(m.x + side * 12 * UNIT, m.y - 6 * UNIT, 46);
					}
					newMote(m, false);
				}
				break;
			}
			default:		// Sand trickles down
				m.y += 5 * UNIT + (m.speed >> 1);
				addPast(m.x, m.y, 60);
				if (m.y > (HEIGHT - 20) * UNIT) {
					newMote(m, false);
				}
				break;
		}
	}
}

void LiveClock::step() {
	const uint8_t all = (1 << DISPLAYS) - 1;
	uint8_t percent = style == FLIP && speed < 50 ? 50 : speed;		// A card is down before the next second
	uint8_t changing = 0;
	for (uint8_t d = 0; d < DISPLAYS; d++) {
		changing |= morph[d] > 0 ? 1 << d : 0;
	}

	uint16_t now = due + percent;
	uint8_t moved = now >= 100 ? all : changing;
	if (now < 100 && changing && style != FLIP) {
		advance(changing, false);
	}
	for (; now >= 100; now -= 100) {
		advance(all, true);
	}
	due = now;

	// Between two steps the light goes from the one to the other
	for (uint8_t d = 0; d < DISPLAYS; d++) {
		if (moved >> d & 1) {
			eased[d] = 0;
		}
		ease[d] = changing >> d & 1 || due + percent > 100 ? 100 : due + percent;
	}
}

// Moves some displays on by a step. With everything, what goes past all of them too.
void LiveClock::advance(uint8_t displays, bool everything) {
	if (everything) {
		frame++;
	}

	if (isScene()) {
		stepScene(displays, everything);
		return;
	}
	if (style == FLIP) {
		for (uint8_t &m : morph) {
			m = 0;
		}
		for (uint8_t &f : flip) {
			if (f < FLIP_FRAMES) {
				f++;
			}
		}
		return;
	}
	if (isNixie()) {
		for (uint8_t d = 0; d < DISPLAYS; d++) {
			if (!(displays >> d & 1)) {
				continue;
			}
			morph[d] -= morph[d] > 0 ? 1 : 0;
			if (flip[d] < NIXIE_FRAMES && ++flip[d] == NIXIE_OUT) {
				masked[d] = false;		// Dark: the other digit
				burns[d] = 0;
			}
			// A colon that blinks doesn't go out altogether
			uint8_t to = flip[d] < NIXIE_OUT ? 0 : glyphs[d] == ' ' ? 84 : 255;
			int16_t change = to - burns[d];
			burns[d] += change / 3 + (change > 0 ? 1 : change < 0 ? -1 : 0);
		}
		return;
	}
	if (style == BALLOON) {
		for (uint8_t d = 0; d < DISPLAYS; d++) {
			if (displays >> d & 1) {
				flip[d] += flip[d] < POP_FRAMES ? 1 : 0;
				morph[d] -= morph[d] > 0 ? 1 : 0;
			}
		}
		return;
	}
	if (isTiled()) {
		for (uint8_t d = 0; d < DISPLAYS; d++) {
			if (glyphs[d] == NONE || !(displays >> d & 1)) {
				continue;
			}
			if (!masked[d]) {
				maskTiles(d);
			}
			if (morph[d] > 0) {
				morph[d]--;
			}
			if (style == CODE) {
				stepCode(d);
			} else if (style == SUPERCOMPUTER) {
				stepBlinkers(d);
			} else {
				stepConsole(d);
			}
		}
		return;
	}
	if (isLiquid()) {
		if (everything) {
			moveSurface();
		}
		for (uint8_t d = 0; d < DISPLAYS; d++) {
			if (glyphs[d] == NONE || !(displays >> d & 1)) {
				continue;
			}
			uint8_t *grid = lightOf(d);
			for (int16_t i = 0; i < COLUMNS * ROWS; i++) {
				grid[i] = 0;
			}
			if (morph[d] == MORPH_FRAMES) {		// The digit's weight on the pool
				for (int16_t c = 12; c < COLUMNS - 12; c++) {
					rising[d * COLUMNS + c] -= 16;
				}
			}
			moveParticles(d);
			drawPool(d);
		}
		moveDrops(displays, everything);
		return;
	}

	for (uint8_t d = 0; d < DISPLAYS; d++) {
		if (glyphs[d] == NONE || !(displays >> d & 1)) {
			continue;
		}
		if (style == FIRE) {
			burn(d);
		} else {
			fade(d);
		}
		if (style == AURORA) {
			drawSky(d);
		} else if (style == LIGHTNING) {
			drawBolts(d);
		} else if (style == SAND) {
			drawDune(d);
		} else if (style == LAVA) {
			drawBubbles(d);
		}
		moveParticles(d);
	}
	if (everything) {
		moveMotes();
	}
}

// How near each cell is to the digit's strokes: 255 on them, 0 from 11 pixels away
void LiveClock::findNear(uint8_t d) {
	uint8_t *near = nearOf(d);
	for (int16_t i = 0; i < COLUMNS * ROWS; i++) {
		near[i] = 0;
	}
	masked[d] = true;
	const uint8_t (*points)[2] = livePoints(shapes[d]);
	for (uint8_t p = 0; points != nullptr && p < LIVE_POINTS; p++) {
		int16_t column = points[p][0] / CELL, row = points[p][1] / CELL;
		for (int16_t r = row - 4; r <= row + 4; r++) {
			for (int16_t c = column - 4; c <= column + 4; c++) {
				if (r < 0 || r >= ROWS || c < 0 || c >= COLUMNS) {
					continue;
				}
				int16_t dx = c * CELL - points[p][0], dy = r * CELL - points[p][1];
				int16_t away = dx * dx + dy * dy;
				int16_t v = away <= 25 ? 255 : away < 121 ? 255 * (121 - away) / 96 : 0;
				uint8_t &cell = near[r * COLUMNS + c];
				cell = v > cell ? v : cell;
			}
		}
	}
}

// The light as clarity has it: at least so much on the digit, once it's there, and less of it elsewhere
uint8_t LiveClock::clearer(uint8_t d, uint8_t v, uint8_t near, bool pool) const {
	if (near < 255 && !pool) {
		v -= (uint32_t)v * clarity * (255 - near) / 30000;		// 85% less at most
	}
	uint32_t least = (uint32_t)near * clarity * (MORPH_FRAMES - morph[d]) * 9 / (MORPH_FRAMES * 1000);	// Up to 229
	if (glyphs[d] == ' ' && !isLiquid()) {
		least /= 4;
	}
	return v > least ? v : least;
}

void LiveClock::render(uint8_t d, int16_t bottom, Push push, void *context) {
	if (glyphs[d] == NONE) {
		return;
	}
	if (isScene()) {
		renderScene(d, bottom, push, context);
		return;
	}
	if (style == FLIP) {
		renderFlip(d, bottom, push, context);
		return;
	}
	if (isNixie()) {
		renderNixie(d, bottom, push, context);
		return;
	}
	if (style == BALLOON) {
		renderBalloon(d, bottom, push, context);
		return;
	}
	if (isTiled()) {
		renderTiles(d, bottom, push, context);
		return;
	}
	renderGrid(d, bottom, push, context);
}

// On its own, as it needs 1.5 KB of the task's stack, that the others then don't have to do without
void LiveClock::renderGrid(uint8_t d, int16_t bottom, Push push, void *context) {
	bool liquid = isLiquid();
	const uint8_t *now = lightOf(d);
	uint8_t *old = shown + (size_t)d * COLUMNS * ROWS;
	bool all = stale[d];
	stale[d] = false;

	// A pixel's colour comes from the four cells around it, so a cell that changed is drawn with the
	// ones above and to the left. All from what's in shown, or an edge would show where drawing stops.
	// A liquid's come from the ring around those too, and it shows small changes more.
	uint64_t changed[ROWS + 1];
	uint16_t pixels[CELL * WIDTH];
	int16_t rows = bottom / CELL;
	const int16_t enough = liquid ? 2 : 7;

	// How far to go from what's shown to the last step
	int16_t part = eased[d] < 100 ? (int16_t)(ease[d] - eased[d]) * 256 / (100 - eased[d]) : 256;
	part = all || part > 256 ? 256 : part;
	eased[d] = ease[d];
	if (clarity > 0 && !masked[d]) {
		findNear(d);
	}
	const uint8_t *near = nearOf(d);

	for (int16_t row = 0; row < ROWS; row++) {
		uint64_t here = 0;
		for (int16_t c = 0; c < COLUMNS; c++) {
			int16_t v = now[row * COLUMNS + c];
			if (clarity > 0) {
				v = clearer(d, v, near[row * COLUMNS + c], liquid && row >= ROWS - 12);
			}
			uint8_t &s = old[row * COLUMNS + c];
			int16_t change = (v - s) * part / 256;
			if (all || change > enough || change < -enough || (part == 256 && v < 4 && s != v)) {
				s += change;
				here |= 1ULL << c;
			}
		}
		changed[row] = here;
	}
	changed[ROWS] = 0;

	for (int16_t row = 1; row <= ROWS && row <= rows; row++) {	// Draws the row above this one
		uint64_t draw = changed[row - 1] | changed[row];
		if (liquid) {
			draw |= (row > 1 ? changed[row - 2] : 0) | (row < ROWS ? changed[row + 1] : 0);
			draw |= draw << 1 | draw >> 1;
			draw &= (1ULL << COLUMNS) - 1;
		}
		if (draw == 0) {
			continue;
		}
		draw |= draw >> 1;

		const uint8_t *top = old + (row - 1) * COLUMNS;
		const uint8_t *below = row < ROWS ? top + COLUMNS : top;
		for (int16_t c = 0; c < COLUMNS;) {
			if (!(draw >> c & 1)) {
				c++;
				continue;
			}
			int16_t end = c + 1;	// On over a single cell that needn't be drawn: starting again costs as much
			while (end < COLUMNS && (draw >> end & 3)) {
				end++;
			}
			int16_t w = (end - c) * CELL;
			for (int16_t i = c; i < end; i++) {
				int16_t r = i + 1 < COLUMNS ? i + 1 : i;
				int16_t a = top[i], b = top[r], e = below[i], f = below[r];
				uint16_t *out = pixels + (i - c) * CELL;
				if (liquid) {
					if (a < 70 && b < 70 && e < 70 && f < 70) {
						for (uint8_t y = 0; y < CELL; y++, out += w) {
							out[0] = out[1] = out[2] = colors[0];
						}
						continue;
					}
					// How the surface slopes at the four corners says how it lies, and that where the light goes
					const uint8_t *above = row > 1 ? top - COLUMNS : top, *under = row < ROWS - 1 ? below + COLUMNS : below;
					int16_t l = i > 0 ? i - 1 : i, rr = r + 1 < COLUMNS ? r + 1 : r;
					int16_t sa = (e - above[i]) * 3 + b - top[l], sb = (f - above[r]) * 3 + top[rr] - a;
					int16_t se = (under[i] - a) * 3 + f - below[l], sf = (under[r] - b) * 3 + below[rr] - e;
					for (int8_t y = 0; y < CELL; y++, out += w) {
						for (int8_t x = 0; x < CELL; x++) {
							int32_t much = ((a * (3 - x) + b * x) * (3 - y) + (e * (3 - x) + f * x) * y) / 9;
							if (much < 70) {
								out[x] = colors[0];
								continue;
							}
							int32_t slope = (sa * (3 - x) + sb * x) * (3 - y) + (se * (3 - x) + sf * x) * y;
							int16_t lies = 128 + slope / 22;
							lies = lies < 2 ? 2 : lies > 255 ? 255 : lies;
							out[x] = colors[much < 76 && style == MERCURY ? 1 + lies * (much - 69) / 7 : lies];
						}
					}
					continue;
				}
				for (uint8_t y = 0; y < CELL; y++, out += w) {
					int16_t left = a * (3 - y) + e * y, right = b * (3 - y) + f * y;
					out[0] = colors[left * 3 * 57 >> 9];
					out[1] = colors[(left * 2 + right) * 57 >> 9];
					out[2] = colors[(left + right * 2) * 57 >> 9];
				}
			}
			push(context, c * CELL, (row - 1) * CELL, w, CELL, pixels);
			c = end;
		}
	}
}
