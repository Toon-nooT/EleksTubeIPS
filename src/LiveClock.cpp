#include "LiveClock.h"
#include "LiveGlyphs.h"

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

void LiveClock::begin(Style style, uint8_t *buffer, uint32_t seed) {
	this->style = style;
	this->seed = seed ? seed : 1;
	light = buffer;
	shown = buffer + BUFFER_SIZE / 2;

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
	resetColors();
	useColors();
	bufferLost();
}

void LiveClock::bufferLost() {
	for (size_t i = 0; i < BUFFER_SIZE; i++) {
		light[i] = 0;
	}
	for (bool &s : stale) {
		s = true;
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
	shapes[display] = glyph;
	morph[display] = MORPH_FRAMES;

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

void LiveClock::moveParticles(uint8_t d) {
	uint8_t *grid = lightOf(d);
	const uint8_t (*points)[2] = livePoints(shapes[d]);
	const Look &look = looks[style];
	bool dark = glyphs[d] == ' ';
	bool settling = morph[d] > 0;
	if (settling) {
		morph[d]--;
	}

	for (Particle &p : particles[d]) {
		p.phase += 3 + (p.pace & 3);

		int32_t tx, ty;
		uint8_t flat = 0;		// How level the stroke is here, 0-255: rays rise from level ones
		if (points == nullptr) {
			// Nothing to show: they glimmer low over the ground
			tx = (int32_t)(p.at >> 9) * UNIT + wave(p.phase) / 8;
			ty = (HEIGHT - 10 - (p.pace >> 3)) * UNIT + wave(p.phase + p.pace) / 2;
		} else {
			// To and fro along a part of the stroke, not past its ends
			int32_t place = p.at + (style == SAND ? 0 : (int32_t)wave((frame >> 1) + p.pace) * 7);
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
			p.vx = (p.vx * keeps + fx * pull) / 16;
			p.vy = (p.vy * keeps + fy * pull) / 16;
			p.x += p.vx;
			p.y += p.vy;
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
	frame++;

	for (uint8_t d = 0; d < DISPLAYS; d++) {
		if (glyphs[d] == NONE) {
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
	moveMotes();
}

void LiveClock::render(uint8_t d, int16_t bottom, Push push, void *context) {
	if (glyphs[d] == NONE) {
		return;
	}
	const uint8_t *now = lightOf(d);
	uint8_t *old = shown + (size_t)d * COLUMNS * ROWS;
	bool all = stale[d];
	stale[d] = false;

	// A pixel's colour comes from the four cells around it, so a cell that changed is drawn with the
	// ones above and to the left. All from what's in shown, or an edge would show where drawing stops.
	uint64_t changed = 0;
	uint16_t pixels[CELL * WIDTH];
	int16_t rows = bottom / CELL;

	for (int16_t row = 0; row <= ROWS; row++) {
		uint64_t here = 0;
		if (row < ROWS) {
			for (int16_t c = 0; c < COLUMNS; c++) {
				int16_t v = now[row * COLUMNS + c];
				uint8_t &s = old[row * COLUMNS + c];
				int16_t change = v - s;
				if (all || change > 7 || change < -7 || (v < 4 && s != v)) {
					s = v;
					here |= 1ULL << c;
				}
			}
		}
		uint64_t draw = changed | here;		// Of the row above this one
		changed = here;
		if (row == 0 || row > rows || draw == 0) {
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
